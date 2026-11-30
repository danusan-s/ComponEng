#include "componeng/audio/audio_component.hpp"
#include "componeng/camera/main_camera.hpp"
#include "componeng/core/transform_component.hpp"
#include "componeng/ecs/archetype/archetype.hpp"
#include "componeng/ecs/component_registry.hpp"
#include "componeng/ecs/entity.hpp"
#include "componeng/ecs/world.hpp"
#include "componeng/physics/collider_component.hpp"
#include "componeng/renderer/component/material_component.hpp"
#include "componeng/renderer/component/mesh_component.hpp"
#include "componeng/serialization/scene_serializer.hpp"
#include "gtest/gtest.h"

#include <cstdio>
#include <cstring>
#include <fstream>
#include <memory>

using namespace componeng::audio;
using namespace componeng::core;
using namespace componeng::ecs;
using namespace componeng::renderer;
using namespace componeng::serialization;
using componeng::serialization::ComponentSerializer;
using componeng::serialization::SceneSerializer;

namespace componeng::serialization {

struct ReferenceComponent {
  static constexpr const char *component_name = "ReferenceComponent";
  ecs::EntityID target = ecs::INVALID_ENTITY;
};

#define REFERENCE_COMPONENT_FIELDS(F, ctx) F(target, ctx)
SERIALIZABLE_COMPONENT(ReferenceComponent, REFERENCE_COMPONENT_FIELDS)
#undef REFERENCE_COMPONENT_FIELDS

} // namespace componeng::serialization

namespace {
struct UnserializedProbe {
  static constexpr const char *component_name = "UnserializedProbe";
  int value = 0;
};
} // namespace

template <typename T> ComponentID reg(ComponentRegistry &r) {
  return r.registerComponent<T>();
}

TEST(SerializationTest, RoundTripMeshComponent) {
  MeshComponent orig;
  orig.meshName = "test_cube";

  auto json = ComponentSerializer<MeshComponent>::serialize(orig);
  auto restored = ComponentSerializer<MeshComponent>::deserialize(json);

  EXPECT_EQ(orig.meshName, restored.meshName);
}

TEST(SerializationTest, RoundTripLongStringMesh) {
  MeshComponent orig;
  orig.meshName = "this_is_a_very_long_mesh_name_that_exceeds_SSO_limit";

  auto json = ComponentSerializer<MeshComponent>::serialize(orig);
  auto restored = ComponentSerializer<MeshComponent>::deserialize(json);

  EXPECT_EQ(orig.meshName, restored.meshName);
}

TEST(SerializationTest, RoundTripMaterialComponent) {
  MaterialComponent orig;
  orig.materialName = "brick_wall_material";

  auto json = ComponentSerializer<MaterialComponent>::serialize(orig);
  auto restored = ComponentSerializer<MaterialComponent>::deserialize(json);

  EXPECT_EQ(orig.materialName, restored.materialName);
}

TEST(SerializationTest, RoundTripAudioComponent) {
  AudioComponent orig;
  orig.audioName = "explosion_sound_effect_high_quality";
  orig.playOnAwake = false;
  orig.loop = true;
  orig.volume = 0.75f;

  auto json = ComponentSerializer<AudioComponent>::serialize(orig);
  auto restored = ComponentSerializer<AudioComponent>::deserialize(json);

  EXPECT_EQ(orig.audioName, restored.audioName);
  EXPECT_EQ(orig.playOnAwake, restored.playOnAwake);
  EXPECT_EQ(orig.loop, restored.loop);
  EXPECT_EQ(orig.volume, restored.volume);
}

TEST(SerializationTest, RoundTripColorComponent) {
  ColorComponent orig;
  orig.color = Vec4(0.25f, 0.5f, 0.75f, 1.0f);

  auto json = ComponentSerializer<ColorComponent>::serialize(orig);
  auto restored = ComponentSerializer<ColorComponent>::deserialize(json);

  EXPECT_FLOAT_EQ(orig.color.x, restored.color.x);
  EXPECT_FLOAT_EQ(orig.color.y, restored.color.y);
  EXPECT_FLOAT_EQ(orig.color.z, restored.color.z);
  EXPECT_FLOAT_EQ(orig.color.w, restored.color.w);
}

TEST(SerializationTest, RoundTripTransformComponent) {
  TransformComponent orig;
  orig.position = Vec3(1.0f, -2.0f, 3.5f);
  orig.rotation = Vec3(0.0f, 90.0f, 45.0f);
  orig.scale = Vec3(2.0f, 2.0f, 2.0f);

  auto json = ComponentSerializer<TransformComponent>::serialize(orig);
  auto restored = ComponentSerializer<TransformComponent>::deserialize(json);

  EXPECT_EQ(orig.position, restored.position);
  EXPECT_EQ(orig.rotation, restored.rotation);
  EXPECT_EQ(orig.scale, restored.scale);
}

TEST(SerializationTest, ArchetypeMigrationPreservesLongStrings) {
  ComponentRegistry reg;
  ComponentID meshCID = reg.registerComponent<MeshComponent>();

  Signature sig1;
  sig1.set(meshCID);
  Archetype arch1;
  arch1.init(sig1, reg);

  arch1.addEntity(1);
  void *slot1 = arch1.writeColumn(meshCID).at(0);
  new (slot1) MeshComponent();
  static_cast<MeshComponent *>(slot1)->meshName =
      "very_long_mesh_name_that_exceeds_sso_for_testing_purposes";

  // Migrate to same-signature archetype using memcpy (safe for
  // trivially-copyable Name)
  Signature sig2 = sig1;
  Archetype arch2;
  arch2.init(sig2, reg);
  arch2.addEntity(1);
  std::memcpy(arch2.writeColumn(meshCID).at(0),
              arch1.writeColumn(meshCID).at(0),
              arch1.writeColumn(meshCID).m_stride);
  arch1.removeEntityAtRow(0);

  auto &moved =
      static_cast<MeshComponent *>(arch2.writeColumn(meshCID).at(0))->meshName;
  EXPECT_EQ(moved, "very_long_mesh_name_that_exceeds_sso_for_testing_purposes");

  auto json = ComponentSerializer<MeshComponent>::serialize(
      *static_cast<MeshComponent *>(arch2.writeColumn(meshCID).at(0)));
  EXPECT_EQ(json["meshName"],
            "very_long_mesh_name_that_exceeds_sso_for_testing_purposes");
}

TEST(SerializationTest, MultipleEntityMigrations) {
  ComponentRegistry reg;
  ComponentID meshCID = reg.registerComponent<MeshComponent>();

  Signature sig1;
  sig1.set(meshCID);
  Archetype arch1;
  arch1.init(sig1, reg);

  for (int i = 0; i < 3; ++i) {
    arch1.addEntity(i + 10);
    void *slot = arch1.writeColumn(meshCID).at(i);
    new (slot) MeshComponent();
    static_cast<MeshComponent *>(slot)->meshName = Name(
        ("entity_" + std::to_string(i) + "_with_a_long_name_to_test").c_str());
  }

  // Migrate using memcpy + removeEntityAtRow (the archetype swap pattern)
  Signature sig2 = sig1;
  Archetype arch2;
  arch2.init(sig2, reg);
  // entity 10 is at row 0 in arch1; migrate it to arch2
  arch2.addEntity(10);
  std::memcpy(arch2.writeColumn(meshCID).at(0),
              arch1.writeColumn(meshCID).at(0),
              arch1.writeColumn(meshCID).m_stride);
  arch1.removeEntityAtRow(0);

  // entity 11 is now at row 0 (entity 10 was at 0, removed, entity 12
  // was at row 2 and got swapped to row 0). entity 11 remains at row 1.
  arch2.addEntity(11);
  std::memcpy(arch2.writeColumn(meshCID).at(1),
              arch1.writeColumn(meshCID).at(1),
              arch1.writeColumn(meshCID).m_stride);
  arch1.removeEntityAtRow(1);

  auto &moved =
      static_cast<MeshComponent *>(arch2.writeColumn(meshCID).at(0))->meshName;
  EXPECT_EQ(moved, "entity_0_with_a_long_name_to_test");

  auto json = ComponentSerializer<MeshComponent>::serialize(
      *static_cast<MeshComponent *>(arch2.writeColumn(meshCID).at(0)));
  EXPECT_EQ(json["meshName"], "entity_0_with_a_long_name_to_test");
}

namespace {

std::unique_ptr<World> makeSceneWorld() {
  auto world = std::make_unique<World>();
  world->registerComponents<TransformComponent, MeshComponent,
                            MaterialComponent, ColorComponent>();
  return world;
}

} // namespace

// End-to-end through SceneSerializer: this is what the editor's Save/Open does.
// Also exercises ComponentInfo::deleter — under ASan a regression here surfaces
// as a leak report rather than a failed assertion.
TEST(SerializationTest, SceneRoundTripPreservesTransformAndColor) {
  const std::string path = "test_scene_roundtrip.json";

  {
    auto world = makeSceneWorld();
    EntityID entity = world->createEntity();
    world->addComponents(
        entity,
        TransformComponent{.position = Vec3(10.0f, -4.0f, 2.5f),
                           .rotation = Vec3(0.0f, 90.0f, 0.0f),
                           .scale = Vec3(3.0f)},
        MeshComponent{.meshName = "cube"},
        MaterialComponent{.materialName = "default_diffuse"},
        ColorComponent{.color = Vec4(0.25f, 0.5f, 0.75f, 1.0f)});

    ASSERT_TRUE(SceneSerializer::save(*world, path));
  }

  auto world = makeSceneWorld();
  ASSERT_TRUE(SceneSerializer::load(*world, path));

  int count = 0;
  world->query().with<TransformComponent, MeshComponent, ColorComponent>().each(
      [&](auto item) {
        const auto &t = componeng::ecs::get<TransformComponent>(item);
        const auto &m = componeng::ecs::get<MeshComponent>(item);
        const auto &c = componeng::ecs::get<ColorComponent>(item);
        ++count;
        EXPECT_EQ(t.position, Vec3(10.0f, -4.0f, 2.5f));
        EXPECT_EQ(t.rotation, Vec3(0.0f, 90.0f, 0.0f));
        EXPECT_EQ(t.scale, Vec3(3.0f));
        EXPECT_EQ(m.meshName, "cube");
        EXPECT_FLOAT_EQ(c.color.x, 0.25f);
        EXPECT_FLOAT_EQ(c.color.y, 0.5f);
        EXPECT_FLOAT_EQ(c.color.z, 0.75f);
        EXPECT_FLOAT_EQ(c.color.w, 1.0f);
      });
  EXPECT_EQ(count, 1);

  std::remove(path.c_str());
}
TEST(SerializationTest, LoadReportsFailureForMissingFile) {
  auto world = makeSceneWorld();
  EXPECT_FALSE(SceneSerializer::load(*world, "no_such_scene_file.json"));
}

TEST(SerializationTest, ClearSceneResetsEntitiesCameraAndTime) {
  auto world = makeSceneWorld();
  const EntityID entity = world->createEntity();
  world->addComponents(entity, TransformComponent{},
                       MeshComponent{.meshName = "cube"});
  world->setResource<componeng::camera::MainCamera>({.entity = entity});
  world->time = 12.5;
  world->simulationTime = 3.25;

  SceneSerializer::clearScene(*world);

  int count = 0;
  world->query().with<TransformComponent>().each([&](auto) { ++count; });
  EXPECT_EQ(count, 0);
  EXPECT_EQ(world->getResource<componeng::camera::MainCamera>().entity,
            INVALID_ENTITY);
  EXPECT_DOUBLE_EQ(world->time, 0.0);
  EXPECT_DOUBLE_EQ(world->simulationTime, 0.0);
}

TEST(SerializationTest, ValidateRejectsMalformedSceneBeforeClearing) {
  const std::string path = "test_scene_validate.json";
  {
    std::ofstream file(path);
    file << "{ not json";
  }
  EXPECT_FALSE(SceneSerializer::validate(path));

  auto world = makeSceneWorld();
  const EntityID entity = world->createEntity();
  world->addComponent(entity, TransformComponent{});
  ASSERT_TRUE(SceneSerializer::save(*world, path));
  EXPECT_TRUE(SceneSerializer::validate(path));

  std::remove(path.c_str());
}

TEST(SerializationTest, SceneUsesLocalEntityIDsForReferences) {
  const std::string path = "test_scene_entity_references.json";
  {
    World world;
    world.registerComponents<ReferenceComponent>();
    EntityID target = world.createEntity();
    EntityID source = world.createEntity();
    world.addComponent(target, ReferenceComponent{});
    world.addComponent(source, ReferenceComponent{.target = target});

    ASSERT_TRUE(SceneSerializer::save(world, path));
  }

  std::ifstream saved(path);
  nlohmann::json json;
  saved >> json;
  ASSERT_EQ(json["entities"].size(), 2);
  ASSERT_TRUE(json["entities"][0].contains("_entityId"));
  ASSERT_TRUE(json["entities"][1].contains("_entityId"));

  World world;
  world.registerComponents<ReferenceComponent>();
  ASSERT_TRUE(SceneSerializer::load(world, path));

  EntityID foundSource = INVALID_ENTITY;
  EntityID foundTarget = INVALID_ENTITY;
  world.query().with<ReferenceComponent>().eachWithEntity(
      [&](EntityID entity, auto item) {
        const auto &reference = componeng::ecs::get<ReferenceComponent>(item);
        if (reference.target == INVALID_ENTITY) {
          foundTarget = entity;
        } else {
          foundSource = entity;
          EXPECT_NE(reference.target, entity);
        }
      });
  EXPECT_NE(foundSource, INVALID_ENTITY);
  EXPECT_NE(foundTarget, INVALID_ENTITY);
  EXPECT_EQ(world.readComponent<ReferenceComponent>(foundSource).target,
            foundTarget);

  std::remove(path.c_str());
}

TEST(SerializationTest, GeneratedFieldMetadataMatchesSerializedFields) {
  const auto &fields = ComponentSerializer<TransformComponent>::fields();
  ASSERT_EQ(fields.size(), 3u);
  EXPECT_STREQ(fields[0].name, "position");
  EXPECT_EQ(fields[0].kind, FieldKind::Vec3);
  EXPECT_STREQ(fields[1].name, "rotation");
  EXPECT_STREQ(fields[2].name, "scale");

  EXPECT_TRUE(has_serialization<TransformComponent>::value);
  EXPECT_FALSE(has_serialization<UnserializedProbe>::value);
}

TEST(SerializationTest, InspectEntityReportsGeneratedFieldsAndValues) {
  World world;
  world.registerComponents<TransformComponent, MeshComponent>();
  EntityID entity = world.createEntity();
  world.addComponents(entity,
                      TransformComponent{.position = Vec3(1.0f, 2.0f, 3.0f)},
                      MeshComponent{.meshName = "cube"});

  const auto inspected = SceneSerializer::inspectEntity(world, entity);
  ASSERT_EQ(inspected.size(), 2u);
  const auto &transform = inspected[0];
  ASSERT_STREQ(transform.name, "TransformComponent");
  ASSERT_TRUE(transform.serializable);
  ASSERT_EQ(transform.fields.size(), 3u);
  EXPECT_STREQ(transform.fields[0].name, "position");
  EXPECT_EQ(transform.values.at("position").size(), 3u);
  EXPECT_FLOAT_EQ(transform.values.at("position").at(0).get<float>(), 1.0f);
}

TEST(SerializationTest, SetFieldLeavesRuntimeOnlyFieldsAlone) {
  World world;
  world.registerComponents<TransformComponent, MeshComponent>();
  EntityID entity = world.createEntity();
  world.addComponents(entity, TransformComponent{},
                      MeshComponent{.meshName = "cube",
                                    .meshID = 17,
                                    .visible = false,
                                    .culled = true,
                                    .fade = 0.25f});

  ASSERT_TRUE(SceneSerializer::setField(world, entity, "MeshComponent",
                                        "meshName", "sphere"));
  const auto &mesh = world.readComponent<MeshComponent>(entity);
  EXPECT_EQ(mesh.meshName, "sphere");
  EXPECT_EQ(mesh.meshID, 17u);
  EXPECT_FALSE(mesh.visible);
  EXPECT_TRUE(mesh.culled);
  EXPECT_FLOAT_EQ(mesh.fade, 0.25f);

  ASSERT_TRUE(
      SceneSerializer::setField(world, entity, "TransformComponent", "position",
                                nlohmann::json::array({1.0f, 2.0f, 3.0f})));
  EXPECT_EQ(world.readComponent<TransformComponent>(entity).position,
            Vec3(1.0f, 2.0f, 3.0f));
}

TEST(SerializationTest, SetFieldEditsNestedSerializedFieldOnly) {
  World world;
  world.registerComponents<componeng::physics::ColliderComponent>();
  EntityID entity = world.createEntity();
  componeng::physics::ColliderComponent collider;
  collider.type = componeng::physics::ColliderType::Sphere;
  collider.transform.position = Vec3(1.0f, 2.0f, 3.0f);
  collider.isTrigger = true;
  world.addComponent(entity, collider);

  ASSERT_TRUE(
      SceneSerializer::setField(world, entity, "ColliderComponent", "transform",
                                nlohmann::json{{"position", {4.0f, 5.0f, 6.0f}},
                                               {"rotation", {0.0f, 0.0f, 0.0f}},
                                               {"scale", {1.0f, 1.0f, 1.0f}}}));

  const auto &stored =
      world.readComponent<componeng::physics::ColliderComponent>(entity);
  EXPECT_EQ(stored.transform.position, Vec3(4.0f, 5.0f, 6.0f));
  EXPECT_EQ(stored.type, componeng::physics::ColliderType::Sphere);
  EXPECT_TRUE(stored.isTrigger);
}
