#pragma once

#include "componeng/ecs/archetype/archetype.hpp"
#include "componeng/ecs/component_registry.hpp"
#include "componeng/ecs/entity.hpp"
#include "componeng/ecs/thread_pool.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <future>
#include <tuple>
#include <type_traits>
#include <utility>
#include <vector>

namespace componeng::ecs {

struct QueryDesc {
  Signature required;
  Signature excluded;
};

/**
 * @brief A component an entity must have; mutability is decided at access time.
 *
 * Declaring a component with with<T>() never bumps a version. The query hands
 * out a chunk/item whose get<T>() is read-only and whose set<T>()/modify<T>()
 * bump T's row version for that entity.
 */
template <typename T> struct Require {
  using Component = T;
  using ColumnPtr = ComponentColumn *;

  static ColumnPtr column(Archetype &archetype, ComponentID id) {
    return &archetype.columnForQuery(id);
  }
  static const T &at(ColumnPtr column, std::size_t row) {
    return column->template get<T>(row);
  }
};

namespace detail {

template <typename...> struct AllDistinct : std::true_type {};
template <typename T, typename... Rest>
struct AllDistinct<T, Rest...>
    : std::bool_constant<(!std::is_same_v<T, Rest> && ...) &&
                         AllDistinct<Rest...>::value> {};

/** Index of the Access whose Component is T, or sizeof...(A) if none. */
template <typename T, typename... A> constexpr std::size_t accessIndex() {
  constexpr bool matches[] = {std::is_same_v<T, typename A::Component>...};
  for (std::size_t i = 0; i < sizeof...(A); ++i) {
    if (matches[i])
      return i;
  }
  return sizeof...(A);
}

} // namespace detail

template <typename... Access> class Query;

/**
 * @brief One entity's declared components, with per-access mutability.
 *
 * get<T>() returns `const T &` and changes no version. set<T>() and modify<T>()
 * bump the row version of T for this entity; the coarse column version is
 * bumped once when the owning query finishes. No mutable reference escapes the
 * query callback.
 */
template <typename... Access> class QueryItem {
private:
  using Columns = std::tuple<typename Access::ColumnPtr...>;

  const Archetype *m_archetype;
  Columns m_columns;
  std::size_t m_row;

public:
  QueryItem(const Archetype &archetype, Columns columns, std::size_t row)
      : m_archetype(&archetype), m_columns(columns), m_row(row) {}

  EntityID entity() const {
    return m_archetype->getEntityForRow(m_row);
  }

  std::size_t row() const {
    return m_row;
  }

  template <typename T> const T &get() const {
    constexpr std::size_t I = detail::accessIndex<T, Access...>();
    static_assert(I < sizeof...(Access),
                  "get<T>() needs T declared with with<>()");
    return std::get<I>(m_columns)->template get<T>(m_row);
  }

  template <typename T> void set(const T &value) const {
    constexpr std::size_t I = detail::accessIndex<T, Access...>();
    static_assert(I < sizeof...(Access),
                  "set<T>() needs T declared with with<>()");
    ComponentColumn *column = std::get<I>(m_columns);
    column->markRowWritten(m_row);
    column->template get<T>(m_row) = value;
  }

  template <typename T, typename Fn> void modify(Fn &&fn) const {
    constexpr std::size_t I = detail::accessIndex<T, Access...>();
    static_assert(I < sizeof...(Access),
                  "modify<T>() needs T declared with with<>()");
    ComponentColumn *column = std::get<I>(m_columns);
    column->markRowWritten(m_row);
    std::forward<Fn>(fn)(column->template get<T>(m_row));
  }
};

/**
 * @brief One archetype's slice of a query.
 *
 * A chunk is a window [begin(), end()) onto the archetype's rows. Accessors
 * are indexed by absolute row, so loop `for (row = begin(); row < end(); ++row)`.
 * The coarse column version supports the cheap "skip this archetype" check;
 * rowVersion<T>(row) supports recomputing only the rows that changed.
 */
template <typename... Access> class QueryChunk {
  template <typename...> friend class Query;

private:
  using Columns = std::tuple<typename Access::ColumnPtr...>;

  const Archetype *m_archetype;
  ComponentRegistry *m_registry;
  ArchetypeID m_id;
  Columns m_columns;
  std::size_t m_begin;
  std::size_t m_end;

  QueryChunk(const Archetype &archetype, ComponentRegistry &registry,
             ArchetypeID id, Columns columns, std::size_t begin,
             std::size_t end)
      : m_archetype(&archetype), m_registry(&registry), m_id(id),
        m_columns(columns), m_begin(begin), m_end(end) {
  }

public:
  /** Stable for the lifetime of the World: archetypes are never removed. */
  ArchetypeID archetypeId() const {
    return m_id;
  }

  /** Total rows in the archetype (not the width of this chunk's window). */
  std::size_t size() const {
    return m_archetype->getEntityCount();
  }

  std::size_t begin() const {
    return m_begin;
  }

  std::size_t end() const {
    return m_end;
  }

  EntityID entity(std::size_t row) const {
    return m_archetype->getEntityForRow(row);
  }

  /** Current coarse version of T's column. */
  template <typename T> ColumnVersion version() const {
    return m_archetype->columnVersion(m_registry->template getComponentID<T>());
  }

  /** Current version of one component instance. */
  template <typename T> RowVersion rowVersion(std::size_t row) const {
    constexpr std::size_t I = detail::accessIndex<T, Access...>();
    static_assert(I < sizeof...(Access),
                  "rowVersion<T>() needs T declared with with<>()");
    return std::get<I>(m_columns)->rowVersion(row);
  }

  template <typename T> const T &get(std::size_t row) const {
    constexpr std::size_t I = detail::accessIndex<T, Access...>();
    static_assert(I < sizeof...(Access),
                  "get<T>() needs T declared with with<>()");
    return std::get<I>(m_columns)->template get<T>(row);
  }

  template <typename T> void set(std::size_t row, const T &value) const {
    constexpr std::size_t I = detail::accessIndex<T, Access...>();
    static_assert(I < sizeof...(Access),
                  "set<T>() needs T declared with with<>()");
    ComponentColumn *column = std::get<I>(m_columns);
    column->markRowWritten(row);
    column->template get<T>(row) = value;
  }

  template <typename T, typename Fn> void modify(std::size_t row, Fn &&fn) const {
    constexpr std::size_t I = detail::accessIndex<T, Access...>();
    static_assert(I < sizeof...(Access),
                  "modify<T>() needs T declared with with<>()");
    ComponentColumn *column = std::get<I>(m_columns);
    column->markRowWritten(row);
    std::forward<Fn>(fn)(column->template get<T>(row));
  }

  /** Read-only row-indexed array; no mutable pointer can bypass versions. */
  template <typename T> const T *data() const {
    constexpr std::size_t I = detail::accessIndex<T, Access...>();
    static_assert(I < sizeof...(Access),
                  "data<T>() needs T declared with with<>()");
    return reinterpret_cast<const T *>(std::get<I>(m_columns)->at(0));
  }
};

/**
 * @brief Forward iterator over a Query, for range-for.
 *
 * Dereferences to a QueryItem. Any set()/modify() calls are flushed when the
 * iterator is destroyed, including an early break out of the loop.
 */
template <typename... Access> class QueryIterator {
private:
  using Columns = std::tuple<typename Access::ColumnPtr...>;

  const std::vector<Archetype *> *m_archetypes;
  ComponentRegistry *m_registry;
  Query<Access...> *m_query;
  bool m_endIterator;
  size_t m_archetypeIndex = 0;
  size_t m_rowIndex = 0;
  Columns m_columns{};

  // Skips empty archetypes and fetches the columns of the one it lands on.
  void enterArchetype() {
    while (m_archetypeIndex < m_archetypes->size() &&
           (*m_archetypes)[m_archetypeIndex]->getEntityCount() == 0) {
      ++m_archetypeIndex;
    }
    if (m_archetypeIndex >= m_archetypes->size())
      return;

    Archetype &archetype = *(*m_archetypes)[m_archetypeIndex];
    m_columns = Columns{Access::column(
        archetype,
        m_registry->template getComponentID<typename Access::Component>())...};
  }

public:
  QueryIterator(const std::vector<Archetype *> &archetypes,
                ComponentRegistry &registry, Query<Access...> *query,
                bool endIterator = false, size_t archetypeIndex = 0)
      : m_archetypes(&archetypes), m_registry(&registry), m_query(query),
        m_endIterator(endIterator), m_archetypeIndex(archetypeIndex) {
    if (!m_endIterator)
      enterArchetype();
  }

  ~QueryIterator() {
    if (m_query && !m_endIterator)
      m_query->flushDirtyColumns();
  }

  QueryIterator(const QueryIterator &) = default;
  QueryIterator &operator=(const QueryIterator &) = default;

  QueryIterator &operator++() {
    if (m_archetypeIndex >= m_archetypes->size())
      return *this;

    ++m_rowIndex;
    if (m_rowIndex >= (*m_archetypes)[m_archetypeIndex]->getEntityCount()) {
      ++m_archetypeIndex;
      m_rowIndex = 0;
      enterArchetype();
    }
    return *this;
  }

  QueryIterator operator++(int) {
    QueryIterator tmp = *this;
    ++(*this);
    return tmp;
  }

  bool operator==(const QueryIterator &other) const {
    return m_archetypeIndex == other.m_archetypeIndex &&
           m_rowIndex == other.m_rowIndex;
  }

  bool operator!=(const QueryIterator &other) const {
    return !(*this == other);
  }

  QueryItem<Access...> operator*() const {
    return QueryItem<Access...>(
        *(*m_archetypes)[m_archetypeIndex], m_columns, m_rowIndex);
  }
};

/**
 * @brief Typed query over entities matching a set of required components.
 *
 * Built from World::query() by chaining with<>():
 *
 *   world.query().with<Mesh, Transform>().each([](auto item) {
 *     const auto &mesh = ecs::get<Mesh>(item);
 *     ecs::modify<Transform>(item, [](auto &transform) {
 *       transform.position = ...;
 *     });
 *   });
 *
 * A component can be declared only once. Mutability is not part of the query
 * declaration: use get<T>() where the callback only reads, and set<T>() or
 * modify<T>() where it writes. exclude<>() filters archetypes and invalidates
 * the match list if called after a first run. Parallel bodies receive disjoint
 * row ranges; bumping row versions there is safe.
 */
template <typename... Access> class Query {
  static_assert(detail::AllDistinct<typename Access::Component...>::value,
                "A component may appear only once in a query");

  template <typename...> friend class Query;

private:
  using Columns = std::tuple<typename Access::ColumnPtr...>;

  std::array<Archetype, MAX_ARCHETYPES> &m_archetypes;
  std::size_t m_archetypeCount = 0;
  std::vector<Archetype *> m_matchingArchetypes;
  bool m_dirty = true;
  ComponentRegistry &m_registry;
  QueryDesc desc;

  Query(std::array<Archetype, MAX_ARCHETYPES> &archetypes,
        std::size_t archetypeCount, ComponentRegistry &registry, QueryDesc d)
      : m_archetypes(archetypes), m_archetypeCount(archetypeCount),
        m_registry(registry), desc(d) {
  }

  ArchetypeID idOf(const Archetype &archetype) const {
    return static_cast<ArchetypeID>(&archetype - m_archetypes.data());
  }

  /** Fetches this query's columns without bumping any version. */
  Columns fetchColumns(Archetype &archetype) const {
    return Columns{Access::column(
        archetype,
        m_registry.template getComponentID<typename Access::Component>())...};
  }

public:
  /** Bumps the coarse version once per archetype that had a mutable access. */
  void flushDirtyColumns() {
    // An unmatched query cannot have handed out any access.
    if (m_dirty)
      return;
    for (Archetype *archetype : m_matchingArchetypes) {
      (archetype
           ->columnForQuery(m_registry.template getComponentID<
                            typename Access::Component>())
           .flushDirtyWrites(),
       ...);
    }
  }

  bool matches(const Archetype &archetype) const {
    return (archetype.m_signature & desc.required) == desc.required &&
           (archetype.m_signature & desc.excluded).none();
  }

  void updateMatchingArchetypes() {
    if (!m_dirty)
      return;

    m_matchingArchetypes.clear();
    // Only [0, m_archetypeCount) has been initialised; scanning the whole
    // MAX_ARCHETYPES array would cost the ceiling rather than the actual
    // number of archetypes, on every query.
    for (std::size_t i = 0; i < m_archetypeCount; ++i) {
      if (matches(m_archetypes[i])) {
        m_matchingArchetypes.push_back(&m_archetypes[i]);
      }
    }
    m_dirty = false;
  }

  Query(std::array<Archetype, MAX_ARCHETYPES> &archetypes,
        std::size_t archetypeCount, ComponentRegistry &registry)
      : m_archetypes(archetypes), m_archetypeCount(archetypeCount),
        m_registry(registry) {
    desc.required = m_registry.makeSignature<typename Access::Component...>();
  }

  /** Adds components an entity must have; does not declare read or write. */
  template <typename... Ts> Query<Access..., Require<Ts>...> with() const {
    QueryDesc next = desc;
    next.required |= m_registry.makeSignature<Ts...>();
    return Query<Access..., Require<Ts>...>(m_archetypes, m_archetypeCount,
                                            m_registry, next);
  }

  /** Skips archetypes holding any of Excl. Not part of the callback. */
  template <typename... Excl> Query &exclude() {
    desc.excluded |= m_registry.makeSignature<Excl...>();
    m_dirty = true;
    return *this;
  }

  template <typename Fn> void each(Fn fn) {
    static_assert(sizeof...(Access) > 0,
                  "Declare components with with<>() before each()");
    updateMatchingArchetypes();

    try {
      for (Archetype *archetype : m_matchingArchetypes) {
        const size_t n = archetype->getEntityCount();
        if (n == 0)
          continue;

        const Columns cols = fetchColumns(*archetype);
        for (size_t i = 0; i < n; ++i)
          fn(QueryItem<Access...>(*archetype, cols, i));
      }
    } catch (...) {
      flushDirtyColumns();
      throw;
    }
    flushDirtyColumns();
  }

  template <typename Fn> void eachWithEntity(Fn fn) {
    static_assert(sizeof...(Access) > 0,
                  "Declare components with with<>() before eachWithEntity()");
    updateMatchingArchetypes();

    try {
      for (Archetype *archetype : m_matchingArchetypes) {
        const size_t n = archetype->getEntityCount();
        if (n == 0)
          continue;

        const Columns cols = fetchColumns(*archetype);
        for (size_t i = 0; i < n; ++i) {
          QueryItem<Access...> item(*archetype, cols, i);
          fn(item.entity(), item);
        }
      }
    } catch (...) {
      flushDirtyColumns();
      throw;
    }
    flushDirtyColumns();
  }

  /** Calls fn once per matching non-empty archetype with its QueryChunk. */
  template <typename Fn> void eachChunk(Fn fn) {
    static_assert(sizeof...(Access) > 0,
                  "Declare components with with<>() before eachChunk()");
    updateMatchingArchetypes();

    try {
      for (Archetype *archetype : m_matchingArchetypes) {
        const size_t n = archetype->getEntityCount();
        if (n == 0)
          continue;

        const QueryChunk<Access...> chunk(*archetype, m_registry,
                                          idOf(*archetype),
                                          fetchColumns(*archetype), 0, n);
        fn(chunk);
      }
    } catch (...) {
      flushDirtyColumns();
      throw;
    }
    flushDirtyColumns();
  }

  /**
   * Like eachChunk(), but large archetypes are split into row ranges that run
   * on the pool. Each task works on disjoint rows, so bumping row versions in
   * set()/modify() is safe; the coarse column versions are flushed here
   * afterwards.
   */
  template <typename Fn> void eachChunkParallel(ThreadPool &pool, Fn fn) {
    static_assert(sizeof...(Access) > 0,
                  "Declare components with with<>() before "
                  "eachChunkParallel()");
    std::vector<std::future<void>> futures;
    updateMatchingArchetypes();

    try {
      for (Archetype *archetype : m_matchingArchetypes) {
        const size_t n = archetype->getEntityCount();
        if (n == 0)
          continue;

        constexpr size_t minChunkSize = 50;

        const Columns cols = fetchColumns(*archetype);
        const ArchetypeID id = idOf(*archetype);

        // Small archetypes run inline: task overhead exceeds the work.
        if (n < minChunkSize) {
          QueryChunk<Access...> chunk(*archetype, m_registry, id, cols, 0, n);
          fn(chunk);
          continue;
        }

        const size_t maxChunks = (n + minChunkSize - 1) / minChunkSize;
        const size_t numThreads = std::min(pool.threadCount(), maxChunks);
        const size_t chunkSize = n / numThreads;

        for (size_t c = 0; c < numThreads; ++c) {
          const size_t start = c * chunkSize;
          const size_t end = (c == numThreads - 1) ? n : start + chunkSize;

          futures.push_back(
              pool.submit([this, archetype, id, cols, start, end, fn]() mutable {
                QueryChunk<Access...> chunk(*archetype, m_registry, id, cols,
                                            start, end);
                fn(chunk);
              }));
        }
      }

      ThreadPool::waitAll(futures);
    } catch (...) {
      flushDirtyColumns();
      throw;
    }
    flushDirtyColumns();
  }

  template <typename Fn> void eachParallel(ThreadPool &pool, Fn fn) {
    static_assert(sizeof...(Access) > 0,
                  "Declare components with with<>() before eachParallel()");
    eachChunkParallel(
        pool, [fn](const QueryChunk<Access...> &chunk) mutable {
          for (size_t i = chunk.begin(); i < chunk.end(); ++i) {
            QueryItem<Access...> item(*chunk.m_archetype, chunk.m_columns, i);
            fn(item);
          }
        });
  }

  QueryIterator<Access...> begin() {
    updateMatchingArchetypes();
    return QueryIterator<Access...>(m_matchingArchetypes, m_registry, this);
  }

  QueryIterator<Access...> end() {
    updateMatchingArchetypes();
    return QueryIterator<Access...>(m_matchingArchetypes, m_registry, this,
                                    /*endIterator=*/true,
                                    m_matchingArchetypes.size());
  }
};

/**
 * Free-function spellings of the query accessors.
 *
 * Inside a generic lambda, `item` and `chunk` have dependent types, so calling
 * a member template requires `item.template get<T>()`. These helpers keep the
 * call sites readable:
 *
 *   world.query().with<Transform>().each([](auto item) {
 *     ecs::modify<Transform>(item, [](auto& t) {
 *       t.position.x = ...;
 *     });
 *   });
 */
template <typename T, typename Proxy> const T &get(const Proxy &proxy) {
  return proxy.template get<T>();
}

template <typename T, typename Proxy>
void set(const Proxy &proxy, const T &value) {
  proxy.template set<T>(value);
}

template <typename T, typename Proxy, typename Fn>
void modify(const Proxy &proxy, Fn &&fn) {
  proxy.template modify<T>(std::forward<Fn>(fn));
}

template <typename T, typename Proxy>
const T &get(const Proxy &proxy, std::size_t row) {
  return proxy.template get<T>(row);
}

template <typename T, typename Proxy>
void set(const Proxy &proxy, std::size_t row, const T &value) {
  proxy.template set<T>(row, value);
}

template <typename T, typename Proxy, typename Fn>
void modify(const Proxy &proxy, std::size_t row, Fn &&fn) {
  proxy.template modify<T>(row, std::forward<Fn>(fn));
}

template <typename T, typename Proxy> const T *data(const Proxy &proxy) {
  return proxy.template data<T>();
}

template <typename T, typename Proxy>
ColumnVersion version(const Proxy &proxy) {
  return proxy.template version<T>();
}

template <typename T, typename Proxy>
RowVersion rowVersion(const Proxy &proxy, std::size_t row) {
  return proxy.template rowVersion<T>(row);
}

} // namespace componeng::ecs
