#include "componeng/serialization/scene_serializer.hpp"

#include "componeng/camera/main_camera.hpp"
#include "componeng/ecs/world.hpp"
#include "componeng/utils/logger.hpp"

#include <cstddef>
#include <cstdint>
#include <exception>
#include <fstream>
#include <unordered_map>
#include <utility>
#include <vector>

namespace componeng::serialization {

namespace {
thread_local const std::unordered_map<ecs::EntityID, EntityLocalID>
    *t_runtimeToLocal = nullptr;
thread_local const std::unordered_map<EntityLocalID, ecs::EntityID>
    *t_localToRuntime = nullptr;

struct EntityRefSaveScope {
  explicit EntityRefSaveScope(
      const std::unordered_map<ecs::EntityID, EntityLocalID> &map) {
    beginEntityReferenceSave(map);
  }
  ~EntityRefSaveScope() {
    endEntityReferenceSave();
  }
  EntityRefSaveScope(const EntityRefSaveScope &) = delete;
  EntityRefSaveScope &operator=(const EntityRefSaveScope &) = delete;
  EntityRefSaveScope(EntityRefSaveScope &&) = delete;
  EntityRefSaveScope &operator=(EntityRefSaveScope &&) = delete;
};

struct EntityRefLoadScope {
  explicit EntityRefLoadScope(
      const std::unordered_map<EntityLocalID, ecs::EntityID> &map) {
    beginEntityReferenceLoad(map);
  }
  ~EntityRefLoadScope() {
    endEntityReferenceLoad();
  }
  EntityRefLoadScope(const EntityRefLoadScope &) = delete;
  EntityRefLoadScope &operator=(const EntityRefLoadScope &) = delete;
  EntityRefLoadScope(EntityRefLoadScope &&) = delete;
  EntityRefLoadScope &operator=(EntityRefLoadScope &&) = delete;
};

} // namespace

void beginEntityReferenceSave(
    const std::unordered_map<ecs::EntityID, EntityLocalID> &runtimeToLocal) {
  t_runtimeToLocal = &runtimeToLocal;
}

void endEntityReferenceSave() {
  t_runtimeToLocal = nullptr;
}

EntityLocalID serializeEntityReference(ecs::EntityID entity) {
  if (entity == ecs::INVALID_ENTITY) {
    return 0;
  }
  if (!t_runtimeToLocal) {
    throw std::runtime_error(
        "Entity reference serialized outside a scene save");
  }
  auto it = t_runtimeToLocal->find(entity);
  if (it == t_runtimeToLocal->end()) {
    throw std::runtime_error("Entity reference points outside the saved scene");
  }
  return it->second;
}

void beginEntityReferenceLoad(
    const std::unordered_map<EntityLocalID, ecs::EntityID> &localToRuntime) {
  t_localToRuntime = &localToRuntime;
}

void endEntityReferenceLoad() {
  t_localToRuntime = nullptr;
}

ecs::EntityID deserializeEntityReference(const nlohmann::json &json) {
  if (json.is_number_unsigned()) {
    EntityLocalID localID = json.get<EntityLocalID>();
    if (localID == 0) {
      return ecs::INVALID_ENTITY;
    }
    if (!t_localToRuntime) {
      throw std::runtime_error(
          "Entity reference deserialized outside a scene load");
    }
    auto it = t_localToRuntime->find(localID);
    if (it == t_localToRuntime->end()) {
      throw std::runtime_error("Unknown local entity reference");
    }
    return it->second;
  }
  if (json.is_number_integer()) {
    EntityLocalID localID = json.get<EntityLocalID>();
    if (localID == 0) {
      return ecs::INVALID_ENTITY;
    }
    if (t_localToRuntime) {
      auto it = t_localToRuntime->find(localID);
      if (it != t_localToRuntime->end()) {
        return it->second;
      }
    }
  }
  throw std::runtime_error("Invalid local entity reference");
}

bool SceneSerializer::validate(const std::string &filename) {
  std::ifstream file(filename);
  if (!file) {
    return false;
  }
  try {
    nlohmann::json data;
    file >> data;
    return data.is_object() && data.contains("entities") &&
           data["entities"].is_array();
  } catch (const std::exception &) {
    return false;
  }
}

void SceneSerializer::clearScene(ecs::World &world) {
  // Snapshot first: destroyEntity() changes the free-ID queue while we walk it.
  std::vector<ecs::EntityID> alive;
  alive.reserve(world.m_entityManager.getLivingEntityCount());
  world.m_entityManager.forEachAlive(
      [&](ecs::EntityID entity) { alive.push_back(entity); });

  for (const ecs::EntityID entity : alive) {
    world.destroyEntity(entity);
  }

  // The destroy pass fills the write buffer; clear both so no system sees
  // destroy events for entities that are already gone.
  world.m_eventBus.clear();
  world.time = 0.0;
  world.simulationTime = 0.0;
  if (world.hasResource<camera::MainCamera>()) {
    world.getResource<camera::MainCamera>() = camera::MainCamera{};
  }
}

bool SceneSerializer::save(ecs::World &world, const std::string &filename) {
  std::array<ecs::Archetype, ecs::MAX_ARCHETYPES> &archetypes =
      world.m_archetypeManager.getArchetypes();
  std::unordered_map<ecs::EntityID, EntityLocalID> runtimeToLocal;

  EntityLocalID localID = 1;
  for (ecs::Archetype &archetype : archetypes) {
    for (std::size_t i = 0; i < archetype.getEntityCount(); ++i) {
      ecs::EntityID entity = archetype.getEntityForRow(i);
      if (runtimeToLocal.find(entity) == runtimeToLocal.end()) {
        runtimeToLocal[entity] = localID++;
      }
    }
  }

  nlohmann::json sceneJson;
  sceneJson["entities"] = nlohmann::json::array();

  beginEntityReferenceSave(runtimeToLocal);
  for (ecs::Archetype &archetype : archetypes) {
    if (archetype.getEntityCount() == 0)
      continue;

    const ecs::Signature &signature = archetype.m_signature;

    // For each entity populate a JSON object with its components
    for (std::size_t i = 0; i < archetype.getEntityCount(); ++i) {
      ecs::EntityID entity = archetype.getEntityForRow(i);
      nlohmann::json entityJson;
      entityJson["_entityId"] = runtimeToLocal.at(entity);

      for (ecs::ComponentID c = 0; c < ecs::MAX_COMPONENTS; ++c) {
        if (!signature.test(c))
          continue;

        const ecs::ComponentInfo &info =
            world.m_componentRegistry.getComponentInfo(c);
        if (!info.serializer) {
          LOG_ERROR(
              "No serializer for component ID %d (%s), skipping serialization",
              c, info.name);
          continue;
        }

        const void *componentPtr = archetype.readColumn(c).at(i);
        entityJson[info.name] = info.serializer(componentPtr);
      }

      if (world.hasResource<camera::MainCamera>() &&
          entity == world.getResource<camera::MainCamera>().entity) {
        entityJson["_isMainCamera"] = true;
        entityJson["_mainCamera"] = runtimeToLocal.at(entity);
      }

      sceneJson["entities"].push_back(entityJson);
    }
  }
  endEntityReferenceSave();

  std::ofstream file(filename);
  if (!file.is_open()) {
    LOG_ERROR("Failed to open file %s for saving scene", filename.c_str());
    return false;
  }

  file << sceneJson.dump(4);
  file.close();
  LOG_INFO("Scene saved to %s", filename.c_str());
  return true;
}

bool SceneSerializer::load(ecs::World &world, const std::string &filename) {
  std::ifstream file(filename);
  if (!file.is_open()) {
    LOG_ERROR("Failed to open file %s for loading scene", filename.c_str());
    return false;
  }

  nlohmann::json sceneJson;
  try {
    file >> sceneJson;
  } catch (const nlohmann::json::parse_error &e) {
    LOG_ERROR("Failed to parse scene %s: %s", filename.c_str(), e.what());
    return false;
  }
  file.close();

  if (!sceneJson.contains("entities") || !sceneJson["entities"].is_array()) {
    LOG_ERROR("Invalid scene format: missing 'entities' array");
    return false;
  }

  ecs::EntityID mainCameraEntity = ecs::INVALID_ENTITY;
  std::unordered_map<EntityLocalID, ecs::EntityID> localToRuntime;
  EntityLocalID nextLocalID = 1;
  std::vector<ecs::EntityID> loadedRuntimeEntities;
  std::vector<EntityLocalID> loadedLocalIDs;

  for (const auto &entityJson : sceneJson["entities"]) {
    EntityLocalID localID = nextLocalID++;
    if (entityJson.contains("_entityId")) {
      const auto &idJson = entityJson["_entityId"];
      if (!idJson.is_number_unsigned() && !idJson.is_number_integer()) {
        LOG_ERROR("Invalid _entityId in scene, skipping entity");
        loadedRuntimeEntities.push_back(ecs::INVALID_ENTITY);
        loadedLocalIDs.push_back(0);
        continue;
      }
      localID = idJson.get<EntityLocalID>();
      if (localID == 0) {
        LOG_ERROR("Invalid zero _entityId in scene, skipping entity");
        loadedRuntimeEntities.push_back(ecs::INVALID_ENTITY);
        loadedLocalIDs.push_back(0);
        continue;
      }
    }
    if (localToRuntime.find(localID) != localToRuntime.end()) {
      LOG_ERROR("Duplicate local entity ID %llu in scene, skipping entity",
                static_cast<unsigned long long>(localID));
      loadedRuntimeEntities.push_back(ecs::INVALID_ENTITY);
      loadedLocalIDs.push_back(0);
      continue;
    }

    ecs::EntityID entity = world.createEntity();
    localToRuntime[localID] = entity;
    loadedRuntimeEntities.push_back(entity);
    loadedLocalIDs.push_back(localID);
  }

  beginEntityReferenceLoad(localToRuntime);
  for (std::size_t entityIndex = 0; entityIndex < sceneJson["entities"].size();
       ++entityIndex) {
    if (entityIndex >= loadedRuntimeEntities.size()) {
      continue;
    }
    const auto &entityJson = sceneJson["entities"][entityIndex];
    ecs::EntityID entity = loadedRuntimeEntities[entityIndex];
    EntityLocalID localID = loadedLocalIDs[entityIndex];
    if (entity == ecs::INVALID_ENTITY) {
      continue;
    }
    LOG_INFO("Created entity %llu from scene",
             static_cast<unsigned long long>(entity));

    for (auto it = entityJson.begin(); it != entityJson.end(); ++it) {
      const std::string &componentName = it.key();
      const nlohmann::json &componentData = it.value();
      LOG_INFO("Adding component %s to entity", componentName.c_str());

      if (componentName == "_entityId" || componentName == "_isMainCamera" ||
          componentName == "_mainCamera") {
        continue;
      }

      // Find component ID by name using O(1) lookup
      ecs::ComponentID componentID;
      try {
        componentID =
            world.m_componentRegistry.getComponentIDByName(componentName);
      } catch (const std::runtime_error &) {
        LOG_ERROR("Unknown component type '%s' in scene, skipping",
                  componentName.c_str());
        continue;
      }

      const ecs::ComponentInfo &info =
          world.m_componentRegistry.getComponentInfo(componentID);
      if (!info.deserializer) {
        LOG_ERROR("No deserializer for component '%s' (ID %d), skipping",
                  componentName.c_str(), componentID);
        continue;
      }

      // Scene data is untrusted; a malformed field must skip its component
      // rather than abort the whole load.
      void *componentPtr = nullptr;
      try {
        componentPtr = info.deserializer(componentData);
      } catch (const std::exception &e) {
        LOG_ERROR("Failed to deserialize component '%s': %s, skipping",
                  componentName.c_str(), e.what());
        continue;
      }

      // addComponentById memcpys the bytes into archetype storage, so the
      // heap object the deserializer handed back must be released here --
      // including if that call throws.
      try {
        world.addComponentById(entity, componentID, componentPtr);
      } catch (...) {
        if (info.deleter) {
          info.deleter(componentPtr);
        }
        throw;
      }
      if (info.deleter) {
        info.deleter(componentPtr);
      }
    }

    if (entityJson.contains("_isMainCamera") &&
        entityJson["_isMainCamera"].get<bool>()) {
      mainCameraEntity = entity;
    }
    if (entityJson.contains("_mainCamera")) {
      EntityLocalID cameraLocalID =
          entityJson["_mainCamera"].get<EntityLocalID>();
      if (cameraLocalID == localID) {
        mainCameraEntity = entity;
      }
    }
  }
  endEntityReferenceLoad();

  if (mainCameraEntity != ecs::INVALID_ENTITY) {
    world.setResource(camera::MainCamera{mainCameraEntity});
    LOG_INFO("Main camera set to entity %llu",
             static_cast<unsigned long long>(mainCameraEntity));
  }

  LOG_INFO("Scene loaded from %s", filename.c_str());
  return true;
}

/** Inspector snapshots use the runtime IDs as their local IDs, so an entity
 *  reference in any component resolves without a scene-level ID mapping. */
void SceneSerializer::collectIdentityReferences(
    ecs::World &world,
    std::unordered_map<ecs::EntityID, EntityLocalID> &toLocal,
    std::unordered_map<EntityLocalID, ecs::EntityID> &toRuntime) {
  auto &archetypes = world.m_archetypeManager.getArchetypes();
  for (auto &archetype : archetypes) {
    for (std::size_t i = 0; i < archetype.getEntityCount(); ++i) {
      const ecs::EntityID entity = archetype.getEntityForRow(i);
      toLocal[entity] = entity;
      toRuntime[entity] = entity;
    }
  }
}

std::vector<InspectedComponent>
SceneSerializer::inspectEntity(ecs::World &world, ecs::EntityID entity) {
  std::vector<InspectedComponent> result;
  if (entity == ecs::INVALID_ENTITY)
    return result;

  const ecs::EntityRecord record = world.m_entityManager.getRecord(entity);
  if (record.generation % 2 == 0)
    return result; // Destroyed ID: its generation has been closed.
  ecs::Archetype *archetype = world.archetypeOf(record);
  if (!archetype)
    return result;

  std::unordered_map<ecs::EntityID, EntityLocalID> toLocal;
  std::unordered_map<EntityLocalID, ecs::EntityID> toRuntime;
  collectIdentityReferences(world, toLocal, toRuntime);
  EntityRefSaveScope scope(toLocal);

  for (ecs::ComponentID c = 0; c < ecs::MAX_COMPONENTS; ++c) {
    if (!archetype->m_signature.test(c))
      continue;

    const ecs::ComponentInfo &info =
        world.m_componentRegistry.getComponentInfo(c);
    InspectedComponent item;
    item.name = info.name;
    item.serializable =
        info.serializationAvailable && info.serializer != nullptr;
    if (info.fields) {
      item.fields.reserve(info.fields->size());
      for (const FieldInfo &field : *info.fields) {
        item.fields.push_back({field.name, field.kind});
      }
    }
    if (item.serializable) {
      const void *ptr = archetype->readColumn(c).at(record.row);
      try {
        item.values = info.serializer(ptr);
      } catch (...) {
        item.serializable = false;
        item.values = nullptr;
      }
    }
    result.push_back(std::move(item));
  }
  return result;
}

bool SceneSerializer::setField(ecs::World &world, ecs::EntityID entity,
                               const std::string &componentName,
                               const std::string &fieldName,
                               const nlohmann::json &value) {
  if (entity == ecs::INVALID_ENTITY)
    return false;

  const ecs::EntityRecord record = world.m_entityManager.getRecord(entity);
  if (record.generation % 2 == 0)
    return false;
  ecs::Archetype *archetype = world.archetypeOf(record);
  if (!archetype)
    return false;

  ecs::ComponentID componentID;
  try {
    componentID = world.m_componentRegistry.getComponentIDByName(componentName);
  } catch (...) {
    return false;
  }
  if (!archetype->m_signature.test(componentID))
    return false;

  const ecs::ComponentInfo &info =
      world.m_componentRegistry.getComponentInfo(componentID);
  if (!info.serializationAvailable || !info.fields)
    return false;

  const FieldInfo *field = nullptr;
  for (const FieldInfo &candidate : *info.fields) {
    if (fieldName == candidate.name) {
      field = &candidate;
      break;
    }
  }
  if (!field || !field->set)
    return false;

  std::unordered_map<ecs::EntityID, EntityLocalID> toLocal;
  std::unordered_map<EntityLocalID, ecs::EntityID> toRuntime;
  collectIdentityReferences(world, toLocal, toRuntime);
  EntityRefLoadScope scope(toRuntime);
  try {
    ecs::ComponentColumn &column = archetype->writeColumn(componentID);
    field->set(column.at(record.row), value);
    column.bumpRow(record.row);
  } catch (...) {
    return false;
  }
  return true;
}

} // namespace componeng::serialization
