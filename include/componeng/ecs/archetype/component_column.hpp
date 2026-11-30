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
                  void (*destructor)(void *) = nullptr)
      // Order must match declaration order; members initialize in the latter
      // regardless of how they are listed here.
      : m_buffer(alignment), m_destructor(destructor), m_stride(componentSize) {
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
        m_version(other.m_version),
        m_rowVersions(std::move(other.m_rowVersions)),
        m_nextRowVersion(other.m_nextRowVersion.load(std::memory_order_relaxed)),
        m_dirty(other.m_dirty.load(std::memory_order_relaxed)),
        m_stride(other.m_stride), m_count(other.m_count) {
    other.m_destructor = nullptr;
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
      m_version = other.m_version;
      m_rowVersions = std::move(other.m_rowVersions);
      m_nextRowVersion.store(other.m_nextRowVersion.load(std::memory_order_relaxed),
                             std::memory_order_relaxed);
      m_dirty.store(other.m_dirty.load(std::memory_order_relaxed),
                    std::memory_order_relaxed);
      m_stride = other.m_stride;
      m_count = other.m_count;

      other.m_destructor = nullptr;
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

  void pushBackEmpty() {
    if (m_count >= m_buffer.capacity() / m_stride) {
      size_t newCapacity =
          m_buffer.capacity() == 0 ? 8 : m_buffer.capacity() * 2;
      m_buffer.resize(newCapacity * m_stride);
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
      if (m_destructor)
        m_destructor(at(row));
      std::memcpy(at(row), at(m_count - 1), m_stride);
      // The version travels with the data, then changes so caches comparing
      // against the old row cannot mistake it for the same instance.
      bumpRow(row);
    } else if (m_destructor) {
      m_destructor(at(row));
    }
    m_rowVersions.pop_back();
    --m_count;
  }
};

} // namespace componeng::ecs
