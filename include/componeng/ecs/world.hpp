#pragma once

#include "componeng/ecs/archetype/archetype.hpp"
#include "componeng/ecs/archetype/archetype_manager.hpp"
#include "componeng/ecs/component_registry.hpp"
#include "componeng/ecs/entity.hpp"
#include "componeng/ecs/entity_manager.hpp"
#include "componeng/ecs/query.hpp"
#include "componeng/ecs/resource_manager.hpp"
#include "componeng/ecs/system_manager.hpp"
#include "componeng/ecs/thread_pool.hpp"
#include "componeng/events/event_bus.hpp"
#include "componeng/renderer/backend/api/rhi/device.hpp"
#include "componeng/utils/logger.hpp"

#include <memory>
#include <type_traits>

namespace componeng::serialization {
class SceneSerializer;
}

namespace componeng::ecs {

/**
 * @brief Central ECS world that ties together all subsystems.
 *
 * Provides the public API for entity/component lifecycle management,
 * system registration/execution, singleton components, and typed queries.
 * Internally delegates to EntityManager, ComponentRegistry, ArchetypeManager,
 * SystemManager, and ThreadPool.
 */
class World {
  friend class serialization::SceneSerializer;

private:
  ComponentRegistry m_componentRegistry;
  EntityManager m_entityManager;
  SystemManager m_systemManager;
  ArchetypeManager m_archetypeManager;
  ThreadPool m_threadPool;
  events::EventBus m_eventBus;
  ResourceManager m_resourceManager;

  /** @return the entity's archetype, or nullptr if it has no components. */
  Archetype *archetypeOf(const EntityRecord &record) {
    return record.archetypeId == INVALID_ARCHETYPE
               ? nullptr
               : &m_archetypeManager.getByID(record.archetypeId);
  }

  /** @return the entity's component signature; empty if it has none. */
  Signature signatureOf(const EntityRecord &record) {
    Archetype *archetype = archetypeOf(record);
    return archetype ? archetype->m_signature : Signature{};
  }

  void migrateEntityToArchetype(std::size_t oldRow, Signature oldSig,
                                Signature newSig, Archetype *oldArchetype,
                                Archetype &newArchetype, std::size_t newRow) {
    if (!oldArchetype)
      return;

    const Signature carried = oldSig & newSig;
    // Move-construct carried components into destination row, then destroy the
    // moved-from source objects. Non-carried components are destroyed later by
    // removeEntityAtRow().
    for (ComponentID c = 0; c < MAX_COMPONENTS; ++c) {
      if (!carried.test(c))
        continue;
      auto &src = oldArchetype->columnForQuery(c);
      auto &dst = newArchetype.writeColumn(c);
      dst.moveConstructInto(newRow, src.at(oldRow));
      src.destroyAt(oldRow);
    }

    EntityID moved = oldArchetype->removeEntityAtRow(oldRow, carried);
    if (moved != INVALID_ENTITY) {
      EntityRecord movedRecord = m_entityManager.getRecord(moved);
      movedRecord.row = oldRow;
      m_entityManager.setRecord(moved, movedRecord);
    }
  }

public:
  double time = 0.0f;           // Elapsed engine time.
  double simulationTime = 0.0f; // Elapsed time passed to update().

  EntityID createEntity();
  void destroyEntity(EntityID entity);
  void createSystems();
  void updateSystems(float deltaTime);
  void destroySystems();
  ThreadPool &threadPool();

  /** Calls fn(name, ms) for each system's last onUpdate time; see
   *  SystemManager::forEachSystemTiming. */
  template <typename Fn> void forEachSystemTiming(Fn &&fn) const {
    m_systemManager.forEachSystemTiming(std::forward<Fn>(fn));
  }
  renderer::rhi::IDevice &getRenderDevice();
  double getTime() const;
  double getSimulationTime() const;

  template <typename T> void registerComponent() {
    m_componentRegistry.registerComponent<T>();
  }

  template <typename... Components> void registerComponents() {
    (this->registerComponent<Components>(), ...);
  }

  /**
   * Mutable access to an entity's component. Counts as a write: it bumps that
   * component instance's row version and the archetype's coarse column
   * version. Use readComponent when the data is only inspected.
   */
  template <typename T> T &getComponent(EntityID entity) {
    EntityRecord record = m_entityManager.getRecord(entity);
    ComponentID componentID = m_componentRegistry.getComponentID<T>();

    Archetype *archetype = archetypeOf(record);
    if (!archetype || !archetype->m_signature.test(componentID)) {
      throw std::runtime_error("Entity does not have component");
    }

    return archetype->write<T>(componentID, record.row);
  }

  /** Read-only counterpart of getComponent; leaves versions alone. */
  template <typename T> const T &readComponent(EntityID entity) {
    EntityRecord record = m_entityManager.getRecord(entity);
    ComponentID componentID = m_componentRegistry.getComponentID<T>();

    Archetype *archetype = archetypeOf(record);
    if (!archetype || !archetype->m_signature.test(componentID)) {
      throw std::runtime_error("Entity does not have component");
    }

    return archetype->read<T>(componentID, record.row);
  }

  /** Like getComponent, but returns nullptr instead of throwing when the
   *  entity lacks T. One lookup, where hasComponent + getComponent is two.
   *  Counts as a write, like getComponent. */
  template <typename T> T *tryGetComponent(EntityID entity) {
    EntityRecord record = m_entityManager.getRecord(entity);
    ComponentID componentID = m_componentRegistry.getComponentID<T>();

    Archetype *archetype = archetypeOf(record);
    if (!archetype || !archetype->m_signature.test(componentID)) {
      return nullptr;
    }

    return &archetype->write<T>(componentID, record.row);
  }

  /** Read-only counterpart of tryGetComponent. */
  template <typename T> const T *tryReadComponent(EntityID entity) {
    EntityRecord record = m_entityManager.getRecord(entity);
    ComponentID componentID = m_componentRegistry.getComponentID<T>();

    Archetype *archetype = archetypeOf(record);
    if (!archetype || !archetype->m_signature.test(componentID)) {
      return nullptr;
    }

    return &archetype->read<T>(componentID, record.row);
  }

  template <typename T> void addComponent(EntityID entity, T component) {
    addComponents(entity, std::move(component));
  }

  template <typename... Ts>
    requires(detail::AllDistinct<std::decay_t<Ts>...>::value)
  void addComponents(EntityID entity, Ts &&...components) {
    EntityRecord record = m_entityManager.getRecord(entity);

    Archetype *oldArchetype = archetypeOf(record);
    Signature oldSig = oldArchetype ? oldArchetype->m_signature : Signature{};

    if ((oldSig & m_componentRegistry.makeSignature<std::decay_t<Ts>...>())
            .any()) {
      throw std::runtime_error("Entity already has component");
    }

    Signature newSig =
        oldSig | m_componentRegistry.makeSignature<std::decay_t<Ts>...>();

    ArchetypeID newArchetypeId =
        m_archetypeManager.getOrCreate(newSig, m_componentRegistry);
    Archetype &newArchetype = m_archetypeManager.getByID(newArchetypeId);
    std::size_t newRow = newArchetype.addEntity(entity);

    migrateEntityToArchetype(record.row, oldSig, newSig, oldArchetype,
                             newArchetype, newRow);

    ([&](auto &&component) {
      using Component = std::decay_t<decltype(component)>;
      ComponentColumn &column = newArchetype.writeColumn(
          m_componentRegistry.getComponentID<Component>());
      column.bumpRow(newRow);
      new (column.at(newRow))
          Component(std::forward<decltype(component)>(component));
    }(components),
     ...);

    record.archetypeId = newArchetypeId;
    record.row = static_cast<std::uint32_t>(newRow);
    m_entityManager.setRecord(entity, record);
  }

  void addComponentById(EntityID entity, ComponentID componentID,
                        const void *componentData) {
    EntityRecord record = m_entityManager.getRecord(entity);

    Archetype *oldArchetype = archetypeOf(record);
    Signature oldSig = oldArchetype ? oldArchetype->m_signature : Signature{};

    if (oldSig.test(componentID)) {
      throw std::runtime_error("Entity already has component");
    }

    Signature newSig = oldSig;
    newSig.set(componentID);

    ArchetypeID newArchetypeId =
        m_archetypeManager.getOrCreate(newSig, m_componentRegistry);
    Archetype &newArchetype = m_archetypeManager.getByID(newArchetypeId);
    std::size_t newRow = newArchetype.addEntity(entity);

    migrateEntityToArchetype(record.row, oldSig, newSig, oldArchetype,
                             newArchetype, newRow);

    ComponentColumn &column = newArchetype.writeColumn(componentID);
    // componentData points to a live source object (e.g. deserializer output).
    // Move-construct into storage; caller destroys/frees the source.
    column.moveConstructInto(newRow, const_cast<void *>(componentData));

    record.archetypeId = newArchetypeId;
    record.row = static_cast<std::uint32_t>(newRow);
    m_entityManager.setRecord(entity, record);
  }

  template <typename T> void removeComponent(EntityID entity) {
    ComponentID componentID = m_componentRegistry.getComponentID<T>();
    EntityRecord record = m_entityManager.getRecord(entity);

    Archetype *oldArchetype = archetypeOf(record);
    Signature oldSig = oldArchetype ? oldArchetype->m_signature : Signature{};

    if (!oldSig.test(componentID)) {
      throw std::runtime_error("Entity does not have component");
    }

    Signature newSig = oldSig;
    newSig.reset(componentID);

    // Dropping the last component leaves no signature, and an empty signature
    // has no archetype -- the entity simply stops belonging to one.
    if (newSig.none()) {
      EntityID moved = oldArchetype->removeEntityAtRow(record.row);
      if (moved != INVALID_ENTITY) {
        EntityRecord movedRecord = m_entityManager.getRecord(moved);
        movedRecord.row = record.row;
        m_entityManager.setRecord(moved, movedRecord);
      }
      record.archetypeId = INVALID_ARCHETYPE;
      record.row = 0;
      m_entityManager.setRecord(entity, record);
      return;
    }

    ArchetypeID newArchetypeId =
        m_archetypeManager.getOrCreate(newSig, m_componentRegistry);
    Archetype &newArchetype = m_archetypeManager.getByID(newArchetypeId);
    std::size_t newRow = newArchetype.addEntity(entity);

    migrateEntityToArchetype(record.row, oldSig, newSig, oldArchetype,
                             newArchetype, newRow);

    record.archetypeId = newArchetypeId;
    record.row = static_cast<std::uint32_t>(newRow);
    m_entityManager.setRecord(entity, record);
  }

  template <typename T> bool hasComponent(EntityID entity) {
    ComponentID componentID = m_componentRegistry.getComponentID<T>();
    EntityRecord record = m_entityManager.getRecord(entity);
    Archetype *archetype = archetypeOf(record);
    return archetype && archetype->m_signature.test(componentID);
  }

  template <typename T> void setResource(T &&value) {
    m_resourceManager.set<T>(std::forward<T>(value));
  }

  template <typename T> T &getResource() {
    return m_resourceManager.get<T>();
  }

  template <typename T> bool hasResource() {
    return m_resourceManager.contains<T>();
  }

  template <typename T> void emitEvent(const T &event) {
    m_eventBus.emit<T>(event);
  }

  template <typename T> const std::vector<T> &getEvents() {
    return m_eventBus.getEvents<T>();
  }

  /**
   * Starts a query. Declare which components an entity must have, then decide
   * per access whether to read or write:
   *
   *   world.query().with<Mesh, Transform>().each([](auto item) {
   *     const auto &mesh = ecs::get<Mesh>(item);
   *     ecs::modify<Transform>(item, [](auto &transform) {
   *       ...
   *     });
   *   });
   *
   * get() leaves versions alone. set() and modify() bump that component
   * instance's row version; the archetype's coarse column version is bumped
   * once when the query finishes. Chunks expose the same accessors by row.
   */
  Query<> query() {
    std::array<Archetype, MAX_ARCHETYPES> &archetypes =
        m_archetypeManager.getArchetypes();
    return Query<>(archetypes, m_archetypeManager.count(), m_componentRegistry);
  }

  template <typename T>
  std::shared_ptr<T>
  registerSystem(SystemGroup group = SystemGroup::Simulation) {
    return m_systemManager.registerSystem<T>(group);
  }

  /** T runs after each of Ts. They may be registered later, and in an earlier
   *  group. The order is resolved when the systems are created. */
  template <typename T, typename... Ts> void addSystemDependencies() {
    m_systemManager.addSystemDependencies<T, Ts...>();
  }

  /** T runs before each of Ts. */
  template <typename T, typename... Ts> void addSystemBefore() {
    m_systemManager.addSystemBefore<T, Ts...>();
  }
};

} // namespace componeng::ecs
