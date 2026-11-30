#pragma once

#include "componeng/core/transform_component.hpp"
#include "componeng/core/types.hpp"
#include "componeng/ecs/archetype/component_column.hpp"
#include "componeng/ecs/entity.hpp"
#include "componeng/ecs/query.hpp"

#include <cstddef>
#include <stdexcept>
#include <vector>

namespace componeng::ecs {
class World;
} // namespace componeng::ecs

namespace componeng::renderer {

/**
 * @brief Model matrices of every Transform+Mesh entity, cached per archetype.
 *
 * The cache is two-level, matching the ECS version contract:
 *
 *  - an archetype's coarse Transform column version is the fast path. When it
 *    has not moved, every matrix is still valid and refresh() returns after
 *    one integer compare.
 *  - when it has moved, refresh() compares each row's per-component version
 *    with the one the matrix was built from and recomputes only changed rows.
 *    Structural changes also move row versions, so a swapped or newly added
 *    entity is never mistaken for the one that used to occupy the row.
 *
 * A row version changes when a system calls set<TransformComponent>() or
 * modify<TransformComponent>() for that entity (or uses mutable world/archetype
 * access at the write site). Query writes are scoped to the callback, so a
 * mutable reference cannot escape and be written later without another bump.
 *
 * Threading: refresh() is serial. models() only reads, so it is safe from
 * parallel query bodies provided every refresh() has already happened.
 */
class TransformMatrixCache {
public:
  /**
   * Brings one archetype's matrices up to date. `chunk` is a QueryChunk that
   * declared TransformComponent and covers the whole archetype, as eachChunk()
   * provides.
   */
  template <typename Chunk> void refresh(const Chunk &chunk) {
    const std::size_t n = chunk.size();
    const ecs::ColumnVersion columnVersion =
        ecs::version<core::TransformComponent>(chunk);
    Slot &slot = slotFor(chunk.archetypeId());

    // Row count is implied by the version (adding or removing a row bumps it);
    // it is checked as well because it costs nothing.
    if (slot.valid && slot.version == columnVersion && slot.models.size() == n) {
      return;
    }

    const core::TransformComponent *transforms =
        ecs::data<core::TransformComponent>(chunk);
    const std::size_t known = slot.models.size();
    slot.models.resize(n);
    slot.rowVersions.resize(n);
    for (std::size_t i = 0; i < n; ++i) {
      const ecs::RowVersion instanceVersion =
          ecs::rowVersion<core::TransformComponent>(chunk, i);
      if (i < known && slot.rowVersions[i] == instanceVersion) {
        continue;
      }
      slot.rowVersions[i] = instanceVersion;
      slot.models[i] = transforms[i].toMatrix();
    }
    slot.version = columnVersion;
    slot.valid = true;
  }

  /**
   * The archetype's matrices, indexed by row.
   * @throws std::runtime_error if the archetype was never refreshed, which
   * means the caller's query reaches archetypes refresh() did not.
   */
  const core::Mat4 *models(ecs::ArchetypeID archetype) const {
    if (archetype >= m_slots.size() || !m_slots[archetype].valid) {
      throw std::runtime_error(
          "TransformMatrixCache: archetype was not refreshed");
    }
    return m_slots[archetype].models.data();
  }

  void clear() {
    m_slots.clear();
  }

private:
  struct Slot {
    std::vector<ecs::RowVersion> rowVersions; // version each matrix is from
    std::vector<core::Mat4> models;
    ecs::ColumnVersion version = 0;
    bool valid = false;
  };

  Slot &slotFor(ecs::ArchetypeID archetype) {
    if (archetype >= m_slots.size()) {
      m_slots.resize(static_cast<std::size_t>(archetype) + 1);
    }
    return m_slots[archetype];
  }

  std::vector<Slot> m_slots;
};

/**
 * @brief The world's shared TransformMatrixCache, refreshed for every
 * archetype that holds both a Transform and a Mesh.
 *
 * Culling and batching both call this at the start of their update, so
 * neither depends on which runs first; the second call finds every archetype
 * unchanged and costs one version compare per archetype. The cache is created
 * as a World resource on first use.
 */
TransformMatrixCache &refreshTransformMatrices(ecs::World &world);

} // namespace componeng::renderer
