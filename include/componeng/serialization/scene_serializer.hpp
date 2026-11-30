#pragma once

#include "componeng/ecs/entity.hpp"
#include "componeng/serialization/component_serializer.hpp"

#include <string>
#include <unordered_map>
#include <vector>

namespace componeng::ecs {
class World;
}

namespace componeng::serialization {

/** One component of an inspected entity: its name, generated field metadata
 *  and the current serialized values (a JSON object keyed by field name).
 *  `values` is null for components without a serializer. */
struct InspectedComponent {
  const char *name = nullptr;
  bool serializable = false;
  std::vector<InspectField> fields;
  nlohmann::json values;
};

class SceneSerializer {
public:
  static bool save(ecs::World &world, const std::string &filename);
  static bool load(ecs::World &world, const std::string &filename);

  /** Read-only snapshot for generic editor panels. Uses the World friendship
   *  so no ECS internals have to become public. Entity references are reported
   *  as their runtime IDs via a temporary identity map. */
  static std::vector<InspectedComponent> inspectEntity(ecs::World &world,
                                                       ecs::EntityID entity);

  /** Applies an edited value to one serialized field in place. Only that
   *  field's row version and its column's coarse version are bumped, so
   *  runtime-only fields and unrelated components are left alone. */
  static bool setField(ecs::World &world, ecs::EntityID entity,
                       const std::string &component, const std::string &field,
                       const nlohmann::json &value);

private:
  static void collectIdentityReferences(
      ecs::World &world,
      std::unordered_map<ecs::EntityID, EntityLocalID> &toLocal,
      std::unordered_map<EntityLocalID, ecs::EntityID> &toRuntime);
};

} // namespace componeng::serialization
