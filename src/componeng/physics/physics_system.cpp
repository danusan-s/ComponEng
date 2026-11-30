#include "componeng/physics/physics_system.hpp"

#include "componeng/core/transform_component.hpp"
#include "componeng/ecs/entity.hpp"
#include "componeng/ecs/world.hpp"
#include "componeng/events/collision_event.hpp"
#include "componeng/physics/broad_phase.hpp"
#include "componeng/physics/collider_component.hpp"
#include "componeng/physics/collision_detection.hpp"
#include "componeng/physics/physics_config.hpp"
#include "componeng/physics/rigidbody_component.hpp"

#include <algorithm>
#include <vector>

namespace componeng::physics {

struct EntityPhysicsData {
  ecs::EntityID entity;
  // Snapshots: collision work happens after the query has finished, so the
  // results are committed through the world only for rows that actually changed.
  core::TransformComponent transform;
  bool hasRigidbody = false;
  RigidBodyComponent rigidbody;
  ColliderComponent collider;
  bool transformChanged = false;
  bool rigidbodyChanged = false;
};

struct CollisionPair {
  size_t indexA;
  size_t indexB;
  CollisionInfo info;
};

static void resolveCollision(EntityPhysicsData &a, EntityPhysicsData &b,
                             const CollisionInfo &info) {
  if (a.collider.isTrigger || b.collider.isTrigger)
    return;

  float inverseMassA = 0.0f;
  float inverseMassB = 0.0f;
  float restitutionA = 0.0f;
  float restitutionB = 0.0f;

  if (a.hasRigidbody && a.rigidbody.type != RigidBodyComponent::Type::Static) {
    if (a.rigidbody.type == RigidBodyComponent::Type::Dynamic) {
      inverseMassA =
          a.rigidbody.mass != 0.0f ? 1.0f / a.rigidbody.mass : 0.0f;
    }
    restitutionA = a.rigidbody.restitution;
  }

  if (b.hasRigidbody && b.rigidbody.type != RigidBodyComponent::Type::Static) {
    if (b.rigidbody.type == RigidBodyComponent::Type::Dynamic) {
      inverseMassB =
          b.rigidbody.mass != 0.0f ? 1.0f / b.rigidbody.mass : 0.0f;
    }
    restitutionB = b.rigidbody.restitution;
  }

  if (inverseMassA == 0.0f && inverseMassB == 0.0f)
    return;

  core::Vec3 velocityA =
      a.hasRigidbody ? a.rigidbody.velocity : core::Vec3(0.0f);
  core::Vec3 velocityB =
      b.hasRigidbody ? b.rigidbody.velocity : core::Vec3(0.0f);
  core::Vec3 relativeVelocity = velocityB - velocityA;

  float velocityAlongNormal = dot(relativeVelocity, info.normal);

  if (velocityAlongNormal > 0.0f)
    return;

  float e = std::max(restitutionA, restitutionB);

  float j = -(1.0f + e) * velocityAlongNormal / (inverseMassA + inverseMassB);

  core::Vec3 impulse = j * info.normal;

  if (a.hasRigidbody && a.rigidbody.type == RigidBodyComponent::Type::Dynamic) {
    a.rigidbody.velocity -= impulse * inverseMassA;
    a.rigidbodyChanged = true;
  }
  if (b.hasRigidbody && b.rigidbody.type == RigidBodyComponent::Type::Dynamic) {
    b.rigidbody.velocity += impulse * inverseMassB;
    b.rigidbodyChanged = true;
  }

  constexpr float percent = 0.8f;
  constexpr float slop = 0.01f;
  float correctionMagnitude = std::max(info.penetration - slop, 0.0f) *
                              percent / (inverseMassA + inverseMassB);
  core::Vec3 correction = correctionMagnitude * info.normal;

  if (a.hasRigidbody && a.rigidbody.type == RigidBodyComponent::Type::Dynamic) {
    a.transform.position -= correction * inverseMassA;
    a.transformChanged = true;
  }
  if (b.hasRigidbody && b.rigidbody.type == RigidBodyComponent::Type::Dynamic) {
    b.transform.position += correction * inverseMassB;
    b.transformChanged = true;
  }
}

void PhysicsSystem::onUpdate(const ecs::SystemState &state) {
  m_accumulatedTime += state.deltaTime;

  const auto &physicsConfig = state.world->getResource<PhysicsConfig>();
  const float fixedTimeStep = physicsConfig.fixedTimeStep;
  core::Vec3 g_gravity = physicsConfig.gravity;

  while (m_accumulatedTime >= fixedTimeStep) {
    m_accumulatedTime -= fixedTimeStep;

    ecs::ThreadPool &pool = state.world->threadPool();
    state.world->query()
        .with<core::TransformComponent, RigidBodyComponent>()
        .eachParallel(pool, [&](auto item) {
          if (ecs::get<RigidBodyComponent>(item).type ==
              RigidBodyComponent::Type::Static)
            return;
          ecs::modify<RigidBodyComponent>(item, [&](auto &rigidbody) {
            if (rigidbody.type == RigidBodyComponent::Type::Dynamic) {
              rigidbody.velocity += g_gravity * fixedTimeStep;
            }
            ecs::modify<core::TransformComponent>(item, [&](auto &transform) {
              transform.position += rigidbody.velocity * fixedTimeStep;
            });
          });
        });

    std::vector<EntityPhysicsData> colliders;

    // Transform and RigidBody are written (the resolver moves bodies and
    // changes their velocity); colliders are only inspected.
    state.world->query()
        .with<core::TransformComponent, RigidBodyComponent, ColliderComponent>()
        .eachWithEntity([&](ecs::EntityID entity, auto item) {
          EntityPhysicsData data;
          data.entity = entity;
          data.transform = ecs::get<core::TransformComponent>(item);
          data.hasRigidbody = true;
          data.rigidbody = ecs::get<RigidBodyComponent>(item);
          data.collider = ecs::get<ColliderComponent>(item);
          colliders.push_back(data);
        });

    state.world->query()
        .with<core::TransformComponent, ColliderComponent>()
        .exclude<RigidBodyComponent>()
        .eachWithEntity([&](ecs::EntityID entity, auto item) {
          EntityPhysicsData data;
          data.entity = entity;
          data.transform = ecs::get<core::TransformComponent>(item);
          data.collider = ecs::get<ColliderComponent>(item);
          colliders.push_back(data);
        });

    size_t n = colliders.size();
    if (n < 2)
      continue;

    // Broad phase: sweep and prune on AABBs to find candidate pairs.
    std::vector<Aabb> bounds(n);
    for (size_t i = 0; i < n; ++i)
      bounds[i] =
          computeColliderAabb(colliders[i].collider, colliders[i].transform);
    const std::vector<std::pair<size_t, size_t>> candidates =
        sweepAndPrune(bounds);
    const size_t numCandidates = candidates.size();
    if (numCandidates == 0)
      continue;

    // Narrow phase: test candidates in parallel chunks.
    size_t numThreads = state.world->threadPool().threadCount();
    size_t chunkSize = std::max(size_t(1), numCandidates / numThreads);

    std::vector<std::vector<CollisionPair>> threadCollisions(numThreads);

    std::vector<std::future<void>> futures;
    for (size_t t = 0; t < numThreads; ++t) {
      size_t pStart = t * chunkSize;
      size_t pEnd = (t == numThreads - 1) ? numCandidates : pStart + chunkSize;

      if (pStart >= numCandidates)
        break;

      futures.push_back(state.world->threadPool().submit([&, t, pStart,
                                                          pEnd]() {
        for (size_t p = pStart; p < pEnd; ++p) {
          const size_t i = candidates[p].first;
          const size_t k = candidates[p].second;
          CollisionInfo info;
          if (!testCollision(colliders[i].collider, colliders[i].transform,
                             colliders[k].collider, colliders[k].transform,
                             info))
            continue;

          threadCollisions[t].push_back({i, k, info});
        }
      }));
    }

    ecs::ThreadPool::waitAll(futures);

    for (size_t t = 0; t < threadCollisions.size(); ++t) {
      for (auto &pair : threadCollisions[t]) {
        resolveCollision(colliders[pair.indexA], colliders[pair.indexB],
                         pair.info);

        state.world->emitEvent<events::CollisionEvent>(
            {.entityA = colliders[pair.indexA].entity,
             .entityB = colliders[pair.indexB].entity,
             .info = pair.info});
      }
    }

    // Commit only snapshots that collision resolution actually changed. The
    // mutable world access happens here, at the write site, so versions are
    // bumped when the data changes rather than when the query read it.
    for (const auto &data : colliders) {
      if (!data.hasRigidbody)
        continue;
      if (data.rigidbodyChanged) {
        auto &rigidbody =
            state.world->getComponent<RigidBodyComponent>(data.entity);
        rigidbody.velocity = data.rigidbody.velocity;
      }
      if (data.transformChanged) {
        auto &transform =
            state.world->getComponent<core::TransformComponent>(data.entity);
        transform.position = data.transform.position;
      }
    }
  }
}

} // namespace componeng::physics
