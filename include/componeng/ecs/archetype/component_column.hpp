#pragma once

#include "componeng/ecs/archetype/aligned_buffer.hpp"

#include <atomic>
#include <cstdint>
#include <cstring>
#include <stdexcept>
#include <vector>

namespace componeng::ecs {

/**
 * Monotonic per-column change counter. Starts at 0 and only ever grows, so a
 * consumer that remembers the value it last saw can tell whether the column
 * has been written to since by comparing for inequality.
 */
using ColumnVersion = std::uint64_t;

/**
 * Monotonic per-row change counter. A consumer that remembers the version of
 * one component instance can tell whether that instance was written since by
 * comparing for inequality. Versions are unique within a column, including
 * across row reuse, so a cache can never mistake a new row for an old one.
 */
using RowVersion = std::uint64_t;

/**
 * @brief A contiguous, type-erased column storing one component type for all
 * entities in an archetype.
 *
 * Components are stored as raw bytes with a known stride (sizeof(T) rounded up
 * to a multiple of alignof(T)). Removal uses swap-remove for O(1) performance,
 * calling the stored destructor callback for non-trivial types to avoid
 * resource leaks.
 *
 * Each column carries two kinds of version:
 *
 *  - a coarse ColumnVersion bumped structurally (row added/removed) or once
 *    after mutable query access, on the calling thread. It lets a cache skip
 *    an entire archetype with one compare.
 *  - one RowVersion per component instance, bumped by mutable access to that
 *    specific row. It lets a cache recompute only changed rows. Workers may
 *    bump disjoint rows concurrently; the coarse counter is never touched
 *    from inside a parallel body.
 */
class ComponentColumn {
private:
  AlignedBuffer m_buffer;
  void (*m_destructor)(void *) = nullptr;
  void (*m_moveConstruct)(void *, void *) = nullptr; // dst, src (src left moved-from)
  bool m_triviallyRelocatable = false;
  ColumnVersion m_version = 0;
  std::vector<RowVersion> m_rowVersions;
  std::atomic<RowVersion> m_nextRowVersion{0};
  std::atomic<bool> m_dirty{false};

  RowVersion nextRowVersion() {
    // Parallel query bodies may mutate disjoint rows of the same column at
    // the same time, so the shared source of unique versions must be atomic.
    return m_nextRowVersion.fetch_add(1, std::memory_order_relaxed) + 1;
  }

public:
  size_t m_stride = 0;
  size_t m_count = 0;

  ComponentColumn(size_t componentSize, size_t alignment,
                  void (*destructor)(void *) = nullptr,
                  void (*moveConstruct)(void *, void *) = nullptr,
                  bool triviallyRelocatable = false)
      // Order must match declaration order; members initialize in the latter
      // regardless of how they are listed here.
      : m_buffer(alignment), m_destructor(destructor), m_moveConstruct(moveConstruct),
        m_triviallyRelocatable(triviallyRelocatable), m_stride(componentSize) {
    if (m_stride % alignment != 0) {
      m_stride = (m_stride / alignment + 1) * alignment;
    }
  }

  ~ComponentColumn() {
    if (m_destructor) {
      for (size_t i = 0; i < m_count; ++i) {
        m_destructor(at(i));
      }
    }
  }

  ComponentColumn(ComponentColumn &&other) noexcept
      : m_buffer(std::move(other.m_buffer)), m_destructor(other.m_destructor),
        m_moveConstruct(other.m_moveConstruct),
        m_triviallyRelocatable(other.m_triviallyRelocatable),
        m_version(other.m_version),
        m_rowVersions(std::move(other.m_rowVersions)),
        m_nextRowVersion(other.m_nextRowVersion.load(std::memory_order_relaxed)),
        m_dirty(other.m_dirty.load(std::memory_order_relaxed)),
        m_stride(other.m_stride), m_count(other.m_count) {
    other.m_destructor = nullptr;
    other.m_moveConstruct = nullptr;
    other.m_triviallyRelocatable = false;
    other.m_version = 0;
    other.m_nextRowVersion.store(0, std::memory_order_relaxed);
    other.m_stride = 0;
    other.m_count = 0;
    other.m_dirty.store(false, std::memory_order_relaxed);
  }

  ComponentColumn &operator=(ComponentColumn &&other) noexcept {
    if (this != &other) {
      m_buffer = std::move(other.m_buffer);
      m_destructor = other.m_destructor;
      m_moveConstruct = other.m_moveConstruct;
      m_triviallyRelocatable = other.m_triviallyRelocatable;
      m_version = other.m_version;
      m_rowVersions = std::move(other.m_rowVersions);
      m_nextRowVersion.store(other.m_nextRowVersion.load(std::memory_order_relaxed),
                             std::memory_order_relaxed);
      m_dirty.store(other.m_dirty.load(std::memory_order_relaxed),
                    std::memory_order_relaxed);
      m_stride = other.m_stride;
      m_count = other.m_count;

      other.m_destructor = nullptr;
      other.m_moveConstruct = nullptr;
      other.m_triviallyRelocatable = false;
      other.m_version = 0;
      other.m_nextRowVersion.store(0, std::memory_order_relaxed);
      other.m_stride = 0;
      other.m_count = 0;
      other.m_dirty.store(false, std::memory_order_relaxed);
    }
    return *this;
  }

  ComponentColumn(const ComponentColumn &) = delete;
  ComponentColumn &operator=(const ComponentColumn &) = delete;

  void *at(std::size_t index) {
    return m_buffer.data() + index * m_stride;
  }

  const void *at(std::size_t index) const {
    return m_buffer.data() + index * m_stride;
  }

  template <typename T> T &get(size_t row) {
    return *reinterpret_cast<T *>(at(row));
  }

  template <typename T> const T &get(size_t row) const {
    return *reinterpret_cast<const T *>(at(row));
  }

  ColumnVersion version() const {
    return m_version;
  }

  /** Current version of one component instance. */
  RowVersion rowVersion(size_t row) const {
    if (row >= m_count) {
      throw std::runtime_error("ComponentColumn: Invalid row index");
    }
    return m_rowVersions[row];
  }

  /** Records that the column's contents changed (or may have). */
  void markWritten() {
    ++m_version;
  }

  /** Records a mutable access to one row, without touching the column counter. */
  void bumpRow(size_t row) {
    if (row >= m_count) {
      throw std::runtime_error("ComponentColumn: Invalid row index");
    }
    m_rowVersions[row] = nextRowVersion();
  }

  /**
   * Records a mutable access granted through a query proxy. The coarse column
   * version is bumped later by flushDirtyWrites(), on the calling thread.
   */
  void markRowWritten(size_t row) {
    bumpRow(row);
    m_dirty.store(true, std::memory_order_relaxed);
  }

  /** Bumps the coarse version once if any row was marked since the last flush. */
  void flushDirtyWrites() {
    if (m_dirty.exchange(false, std::memory_order_acq_rel)) {
      markWritten();
    }
  }

  void reserveRows(size_t desiredRows) {
    const size_t desiredBytes = desiredRows * m_stride;
    if (desiredBytes <= m_buffer.capacity())
      return;

    const size_t align = m_buffer.alignment();
    size_t allocSize = desiredBytes;
    if (allocSize % align != 0) {
      allocSize = (allocSize / align + 1) * align;
    }

    if (m_triviallyRelocatable || m_count == 0) {
      m_buffer.resize(allocSize);
      return;
    }

    // Non-trivial types: allocate fresh storage, move-construct elements, then
    // destroy old elements. We cannot memcpy owning objects.
    std::byte *newData = static_cast<std::byte *>(
        ::operator new(allocSize, std::align_val_t(align)));
    for (size_t i = 0; i < m_count; ++i) {
      void *dst = newData + (i * m_stride);
      void *src = at(i);
      if (m_moveConstruct) {
        m_moveConstruct(dst, src);
      } else {
        std::memcpy(dst, src, m_stride);
      }
      if (m_destructor)
        m_destructor(src);
    }

    // Old elements destroyed; install new storage without copying bytes.
    m_buffer.adoptRawStorage(newData, allocSize, allocSize);
  }

  void pushBackEmpty() {
    if (m_count + 1 > (m_buffer.capacity() / (m_stride == 0 ? 1 : m_stride))) {
      size_t newRows = m_count == 0 ? 8 : m_count * 2;
      reserveRows(newRows);
    }
    m_rowVersions.push_back(nextRowVersion());
    ++m_count;
    markWritten();
  }

  void remove(size_t row) {
    if (row >= m_count) {
      throw std::runtime_error("ComponentColumn: Invalid row index");
    }
    markWritten();
    if (row < m_count - 1) {
      // Destroy destination, move/copy last into it, destroy moved-from last.
      if (m_destructor)
        m_destructor(at(row));
      if (m_triviallyRelocatable) {
        std::memcpy(at(row), at(m_count - 1), m_stride);
      } else if (m_moveConstruct) {
        m_moveConstruct(at(row), at(m_count - 1));
        if (m_destructor)
          m_destructor(at(m_count - 1));
      } else {
        std::memcpy(at(row), at(m_count - 1), m_stride);
      }
      // Fresh version for the moved-in instance.
      m_rowVersions[row] = nextRowVersion();
    } else {
      if (m_destructor)
        m_destructor(at(row));
    }
    m_rowVersions.pop_back();
    --m_count;
  }

  /** Move-constructs into an allocated-but-uninitialized row (e.g. migration
   *  destination). Does not destroy existing row contents. */
  void moveConstructInto(size_t row, void *src) {
    if (row >= m_count) {
      throw std::runtime_error("ComponentColumn: Invalid row index");
    }
    if (m_triviallyRelocatable) {
      std::memcpy(at(row), src, m_stride);
    } else if (m_moveConstruct) {
      m_moveConstruct(at(row), src);
    } else {
      std::memcpy(at(row), src, m_stride);
    }
    bumpRow(row);
  }

  /** Destroys the value in `row` without touching row bookkeeping. */
  void destroyAt(size_t row) {
    if (row >= m_count) {
      throw std::runtime_error("ComponentColumn: Invalid row index");
    }
    if (m_destructor)
      m_destructor(at(row));
  }

  /** For a row whose value was already destroyed, moves the last row into it
   *  (or just drops last when removing the last row). Used by archetype
   *  migration after carried components were moved out. */
  void relocateLastIntoHole(size_t row) {
    if (row >= m_count) {
      throw std::runtime_error("ComponentColumn: Invalid row index");
    }
    markWritten();
    if (row < m_count - 1) {
      if (m_triviallyRelocatable) {
        std::memcpy(at(row), at(m_count - 1), m_stride);
      } else if (m_moveConstruct) {
        m_moveConstruct(at(row), at(m_count - 1));
        if (m_destructor)
          m_destructor(at(m_count - 1));
      } else {
        std::memcpy(at(row), at(m_count - 1), m_stride);
      }
      m_rowVersions[row] = nextRowVersion();
    }
    m_rowVersions.pop_back();
    --m_count;
  }
};

} // namespace componeng::ecs
