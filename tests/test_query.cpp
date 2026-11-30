#include "componeng/ecs/archetype/archetype.hpp"
#include "componeng/ecs/query.hpp"
#include <gtest/gtest.h>

#include <array>
#include <stdexcept>
#include <type_traits>
#include <vector>

struct Pos {
  static constexpr const char *component_name = "Pos";
  float x, y, z;
};
struct Vel {
  static constexpr const char *component_name = "Vel";
  float vx, vy, vz;
};
struct Mass {
  static constexpr const char *component_name = "Mass";
  float value;
};

static componeng::ecs::ComponentRegistry makeRegistry() {
  componeng::ecs::ComponentRegistry reg;
  reg.registerComponent<Pos>();
  reg.registerComponent<Vel>();
  reg.registerComponent<Mass>();
  return reg;
}

// Number of archetypes makeArchetypes() actually initialises.
static constexpr std::size_t ARCHETYPE_COUNT = 3;

static std::array<componeng::ecs::Archetype, componeng::ecs::MAX_ARCHETYPES>
makeArchetypes(componeng::ecs::ComponentRegistry &reg) {
  std::array<componeng::ecs::Archetype, componeng::ecs::MAX_ARCHETYPES> archs;

  // NOTE: keep ARCHETYPE_COUNT in sync with the archetypes built below.
  // Archetype 0: Pos only
  componeng::ecs::Signature sig0;
  sig0.set(reg.getComponentID<Pos>());
  archs[0].init(sig0, reg);
  archs[0].addEntity(0);
  archs[0].addEntity(1);

  // Archetype 1: Pos + Vel
  componeng::ecs::Signature sig1;
  sig1.set(reg.getComponentID<Pos>());
  sig1.set(reg.getComponentID<Vel>());
  archs[1].init(sig1, reg);
  archs[1].addEntity(2);
  archs[1].addEntity(3);

  // Archetype 2: Pos + Vel + Mass
  componeng::ecs::Signature sig2;
  sig2.set(reg.getComponentID<Pos>());
  sig2.set(reg.getComponentID<Vel>());
  sig2.set(reg.getComponentID<Mass>());
  archs[2].init(sig2, reg);
  archs[2].addEntity(4);

  return archs;
}

using componeng::ecs::ColumnVersion;
using componeng::ecs::RowVersion;

static ColumnVersion versionOf(componeng::ecs::Archetype &a,
                               componeng::ecs::ComponentRegistry &reg,
                               componeng::ecs::ComponentID id) {
  (void)reg;
  return a.columnVersion(id);
}

static RowVersion rowVersionOf(componeng::ecs::Archetype &a,
                               componeng::ecs::ComponentRegistry &reg,
                               componeng::ecs::ComponentID id,
                               std::size_t row) {
  (void)reg;
  return a.rowVersion(id, row);
}

// --- Matching ---------------------------------------------------------------

TEST(QueryTest, MatchesRequiredComponents) {
  componeng::ecs::ComponentRegistry reg = makeRegistry();
  auto archs = makeArchetypes(reg);

  auto q = componeng::ecs::Query<>(archs, ARCHETYPE_COUNT, reg).with<Pos>();

  EXPECT_TRUE(q.matches(archs[0]));
  EXPECT_TRUE(q.matches(archs[1]));
  EXPECT_TRUE(q.matches(archs[2]));
}

TEST(QueryTest, MatchesMultipleRequiredComponents) {
  componeng::ecs::ComponentRegistry reg = makeRegistry();
  auto archs = makeArchetypes(reg);

  auto q =
      componeng::ecs::Query<>(archs, ARCHETYPE_COUNT, reg).with<Pos, Vel>();

  EXPECT_FALSE(q.matches(archs[0]));
  EXPECT_TRUE(q.matches(archs[1]));
  EXPECT_TRUE(q.matches(archs[2]));
}

TEST(QueryTest, ExcludeFiltersCorrectly) {
  componeng::ecs::ComponentRegistry reg = makeRegistry();
  auto archs = makeArchetypes(reg);

  auto q =
      componeng::ecs::Query<>(archs, ARCHETYPE_COUNT, reg).with<Pos, Vel>();
  q.exclude<Mass>();

  EXPECT_FALSE(q.matches(archs[2]));
  EXPECT_TRUE(q.matches(archs[1]));
}

TEST(QueryTest, ExcludeAfterFirstIterationInvalidatesMatches) {
  componeng::ecs::ComponentRegistry reg = makeRegistry();
  auto archs = makeArchetypes(reg);

  auto q = componeng::ecs::Query<>(archs, ARCHETYPE_COUNT, reg).with<Pos>();
  int first = 0;
  q.each([&](auto item) {
    (void)componeng::ecs::get<Pos>(item);
    ++first;
  });
  EXPECT_EQ(first, 5);

  q.exclude<Vel>();
  int second = 0;
  q.each([&](auto) { ++second; });
  EXPECT_EQ(second, 2)
      << "exclude() must rematch after the query has already been run";
}

TEST(QueryTest, EachIteratesMatchingArchetypes) {
  componeng::ecs::ComponentRegistry reg = makeRegistry();
  auto archs = makeArchetypes(reg);

  int count = 0;
  auto q = componeng::ecs::Query<>(archs, ARCHETYPE_COUNT, reg).with<Pos>();
  q.each([&](auto) { ++count; });

  EXPECT_EQ(count, 5);
}

TEST(QueryTest, EachWithEntityProvidesEntityID) {
  componeng::ecs::ComponentRegistry reg = makeRegistry();
  auto archs = makeArchetypes(reg);

  std::vector<componeng::ecs::EntityID> entities;
  auto q = componeng::ecs::Query<>(archs, ARCHETYPE_COUNT, reg).with<Pos>();
  q.eachWithEntity([&](componeng::ecs::EntityID entity, auto) {
    entities.push_back(entity);
  });

  EXPECT_EQ(entities.size(), 5u);
  EXPECT_EQ(entities[0], 0u);
  EXPECT_EQ(entities[1], 1u);
  EXPECT_EQ(entities[2], 2u);
}

TEST(QueryTest, ExcludeReturnsReference) {
  componeng::ecs::ComponentRegistry reg = makeRegistry();
  auto archs = makeArchetypes(reg);

  auto q =
      componeng::ecs::Query<>(archs, ARCHETYPE_COUNT, reg).with<Pos, Vel>();
  auto &ref = q.exclude<Mass>();

  EXPECT_EQ(&ref, &q);
  EXPECT_FALSE(q.matches(archs[2]));
}

TEST(QueryTest, EachWithExclude) {
  componeng::ecs::ComponentRegistry reg = makeRegistry();
  auto archs = makeArchetypes(reg);

  int count = 0;
  auto q =
      componeng::ecs::Query<>(archs, ARCHETYPE_COUNT, reg).with<Pos, Vel>();
  q.exclude<Mass>();
  q.each([&](auto) { ++count; });

  EXPECT_EQ(count, 2);
}

// --- Per-access versions ----------------------------------------------------

TEST(QueryAccessTest, AccessorsFollowDeclarationAndConstness) {
  componeng::ecs::ComponentRegistry reg = makeRegistry();
  auto archs = makeArchetypes(reg);

  int count = 0;
  componeng::ecs::Query<>(archs, ARCHETYPE_COUNT, reg)
      .with<Vel, Pos>()
      .each([&](auto item) {
        static_assert(
            std::is_same_v<decltype(componeng::ecs::get<Pos>(item)), const Pos &>);
        static_assert(std::is_void_v<decltype(componeng::ecs::set<Vel>(
                          item, Vel{}))>);
        static_assert(std::is_void_v<decltype(componeng::ecs::modify<Vel>(
                          item, [](auto &) {}))>);
        componeng::ecs::modify<Vel>(item,
                                   [](auto &vel) { vel.vx = 1.0f; });
        (void)componeng::ecs::get<Pos>(item);
        ++count;
      });
  EXPECT_EQ(count, 3);
}

TEST(QueryAccessTest, GetLeavesRowAndColumnVersionsAlone) {
  componeng::ecs::ComponentRegistry reg = makeRegistry();
  auto archs = makeArchetypes(reg);
  const auto pos = reg.getComponentID<Pos>();

  const ColumnVersion columnBefore = versionOf(archs[1], reg, pos);
  const RowVersion rowBefore = rowVersionOf(archs[1], reg, pos, 0);

  componeng::ecs::Query<>(archs, ARCHETYPE_COUNT, reg)
      .with<Pos>()
      .each([](auto item) { (void)componeng::ecs::get<Pos>(item); });

  EXPECT_EQ(versionOf(archs[1], reg, pos), columnBefore);
  EXPECT_EQ(rowVersionOf(archs[1], reg, pos, 0), rowBefore);
}

TEST(QueryAccessTest, ModifyBumpsOnlyThatRowAndColumnOnce) {
  componeng::ecs::ComponentRegistry reg = makeRegistry();
  auto archs = makeArchetypes(reg);
  const auto pos = reg.getComponentID<Pos>();

  const ColumnVersion columnBefore = versionOf(archs[1], reg, pos);
  const RowVersion row0Before = rowVersionOf(archs[1], reg, pos, 0);
  const RowVersion row1Before = rowVersionOf(archs[1], reg, pos, 1);

  componeng::ecs::Query<>(archs, ARCHETYPE_COUNT, reg)
      .with<Pos>()
      .each([&](auto item) {
        if (item.row() == 0)
          componeng::ecs::modify<Pos>(item, [](auto &pos) { pos.x = 7.0f; });
      });

  EXPECT_NE(rowVersionOf(archs[1], reg, pos, 0), row0Before);
  EXPECT_EQ(rowVersionOf(archs[1], reg, pos, 1), row1Before);
  EXPECT_EQ(versionOf(archs[1], reg, pos), columnBefore + 1);
}

TEST(QueryAccessTest, SetReplacesValueAndBumpsOnlyThatRowAndColumnOnce) {
  componeng::ecs::ComponentRegistry reg = makeRegistry();
  auto archs = makeArchetypes(reg);
  const auto pos = reg.getComponentID<Pos>();

  const ColumnVersion columnBefore = versionOf(archs[1], reg, pos);
  const RowVersion row0Before = rowVersionOf(archs[1], reg, pos, 0);
  const RowVersion row1Before = rowVersionOf(archs[1], reg, pos, 1);

  componeng::ecs::Query<>(archs, ARCHETYPE_COUNT, reg)
      .with<Pos>()
      .each([&](auto item) {
        if (item.row() == 0)
          componeng::ecs::set<Pos>(item, Pos{9.0f, 8.0f, 7.0f});
      });

  EXPECT_NE(rowVersionOf(archs[1], reg, pos, 0), row0Before);
  EXPECT_EQ(rowVersionOf(archs[1], reg, pos, 1), row1Before);
  EXPECT_EQ(versionOf(archs[1], reg, pos), columnBefore + 1);

  componeng::ecs::Query<>(archs, ARCHETYPE_COUNT, reg)
      .with<Pos>()
      .each([&](auto item) {
        if (item.row() == 0) {
          const auto &value = componeng::ecs::get<Pos>(item);
          EXPECT_FLOAT_EQ(value.x, 9.0f);
          EXPECT_FLOAT_EQ(value.y, 8.0f);
          EXPECT_FLOAT_EQ(value.z, 7.0f);
        }
      });
}

TEST(QueryAccessTest, UnmatchedArchetypesAreNotBumped) {
  componeng::ecs::ComponentRegistry reg = makeRegistry();
  auto archs = makeArchetypes(reg);
  const auto pos = reg.getComponentID<Pos>();

  const ColumnVersion before = versionOf(archs[2], reg, pos);
  const RowVersion rowBefore = rowVersionOf(archs[2], reg, pos, 0);
  componeng::ecs::Query<>(archs, ARCHETYPE_COUNT, reg)
      .with<Pos, Vel>()
      .exclude<Mass>()
      .each([](auto item) {
        componeng::ecs::modify<Pos>(item, [](auto &pos) { pos.x = 1.0f; });
      });
  EXPECT_EQ(versionOf(archs[2], reg, pos), before);
  EXPECT_EQ(rowVersionOf(archs[2], reg, pos, 0), rowBefore);
}

TEST(QueryAccessTest, EmptyArchetypeIsNotBumped) {
  componeng::ecs::ComponentRegistry reg = makeRegistry();
  auto archs = makeArchetypes(reg);
  const auto mass = reg.getComponentID<Mass>();

  archs[2].removeEntityAtRow(0); // now empty; removal itself bumps
  const ColumnVersion before = versionOf(archs[2], reg, mass);
  componeng::ecs::Query<>(archs, ARCHETYPE_COUNT, reg)
      .with<Mass>()
      .each([](auto item) {
        componeng::ecs::modify<Mass>(item, [](auto &mass) { mass.value = 1.0f; });
      });
  EXPECT_EQ(versionOf(archs[2], reg, mass), before);
}

TEST(QueryAccessTest, WriteIsVisibleThroughRead) {
  componeng::ecs::ComponentRegistry reg = makeRegistry();
  auto archs = makeArchetypes(reg);

  componeng::ecs::Query<>(archs, ARCHETYPE_COUNT, reg)
      .with<Pos>()
      .each([](auto item) {
        componeng::ecs::modify<Pos>(item, [](auto &pos) { pos.x = 7.0f; });
      });

  float sum = 0.0f;
  componeng::ecs::Query<>(archs, ARCHETYPE_COUNT, reg)
      .with<Pos>()
      .each([&](auto item) { sum += componeng::ecs::get<Pos>(item).x; });
  EXPECT_FLOAT_EQ(sum, 35.0f);
}

TEST(QueryAccessTest, EachWithEntityBumpsOnlyTheRequestedRow) {
  componeng::ecs::ComponentRegistry reg = makeRegistry();
  auto archs = makeArchetypes(reg);
  const auto vel = reg.getComponentID<Vel>();

  const ColumnVersion before = versionOf(archs[1], reg, vel);
  const RowVersion row1Before = rowVersionOf(archs[1], reg, vel, 1);
  componeng::ecs::Query<>(archs, ARCHETYPE_COUNT, reg)
      .with<Vel>()
      .eachWithEntity([&](componeng::ecs::EntityID entity, auto item) {
        if (entity == 2)
          componeng::ecs::modify<Vel>(item, [](auto &vel) { vel.vx = 1.0f; });
      });
  EXPECT_EQ(versionOf(archs[1], reg, vel), before + 1);
  EXPECT_NE(rowVersionOf(archs[1], reg, vel, 0), row1Before);
}

TEST(QueryAccessTest, EachParallelWritesAndBumpsColumnOnce) {
  componeng::ecs::ComponentRegistry reg;
  reg.registerComponent<Pos>();
  std::array<componeng::ecs::Archetype, componeng::ecs::MAX_ARCHETYPES> archs;
  componeng::ecs::Signature sig;
  sig.set(reg.getComponentID<Pos>());
  archs[0].init(sig, reg);
  constexpr int kRows = 1000;
  for (int i = 0; i < kRows; ++i)
    archs[0].addEntity(static_cast<componeng::ecs::EntityID>(i));

  const auto pos = reg.getComponentID<Pos>();
  const ColumnVersion before = archs[0].columnVersion(pos);
  std::vector<RowVersion> rowsBefore;
  for (int i = 0; i < kRows; ++i)
    rowsBefore.push_back(archs[0].rowVersion(pos, static_cast<std::size_t>(i)));

  componeng::ecs::ThreadPool pool(4);
  componeng::ecs::Query<>(archs, 1, reg)
      .with<Pos>()
      .eachParallel(pool, [](auto item) {
        componeng::ecs::modify<Pos>(item, [](auto &pos) { pos.x = 3.0f; });
      });

  EXPECT_EQ(archs[0].columnVersion(pos), before + 1);
  for (int i = 0; i < kRows; ++i) {
    ASSERT_NE(archs[0].rowVersion(pos, static_cast<std::size_t>(i)),
              rowsBefore[static_cast<std::size_t>(i)]);
  }
  float sum = 0.0f;
  componeng::ecs::Query<>(archs, 1, reg).with<Pos>().each(
      [&](auto item) { sum += componeng::ecs::get<Pos>(item).x; });
  EXPECT_FLOAT_EQ(sum, 3.0f * kRows);
}

TEST(QueryAccessTest, EachParallelRethrowsTaskExceptions) {
  componeng::ecs::ComponentRegistry reg;
  reg.registerComponent<Pos>();
  std::array<componeng::ecs::Archetype, componeng::ecs::MAX_ARCHETYPES> archs;
  componeng::ecs::Signature sig;
  sig.set(reg.getComponentID<Pos>());
  archs[0].init(sig, reg);
  for (int i = 0; i < 1000; ++i)
    archs[0].addEntity(static_cast<componeng::ecs::EntityID>(i));

  componeng::ecs::ThreadPool pool(4);
  EXPECT_THROW(componeng::ecs::Query<>(archs, 1, reg)
                   .with<Pos>()
                   .eachParallel(pool,
                                 [](auto) { throw std::runtime_error("boom"); }),
               std::runtime_error);
}

TEST(QueryAccessTest, ExcludeAccumulates) {
  componeng::ecs::ComponentRegistry reg = makeRegistry();
  auto archs = makeArchetypes(reg);

  auto q = componeng::ecs::Query<>(archs, ARCHETYPE_COUNT, reg).with<Pos>();
  q.exclude<Vel>();
  q.exclude<Mass>();
  EXPECT_TRUE(q.matches(archs[0]));
  EXPECT_FALSE(q.matches(archs[1]));
  EXPECT_FALSE(q.matches(archs[2]));
}

TEST(QueryAccessTest, RangeForIteratesAndVersionsWrites) {
  componeng::ecs::ComponentRegistry reg = makeRegistry();
  auto archs = makeArchetypes(reg);
  const auto pos = reg.getComponentID<Pos>();
  const auto vel = reg.getComponentID<Vel>();

  const ColumnVersion posBefore = versionOf(archs[1], reg, pos);
  const ColumnVersion velBefore = versionOf(archs[1], reg, vel);
  const RowVersion row1Before = rowVersionOf(archs[1], reg, pos, 1);

  auto q = componeng::ecs::Query<>(archs, ARCHETYPE_COUNT, reg)
               .with<Pos, Vel>();
  int count = 0;
  for (auto item : q) {
    if (item.row() == 0)
      componeng::ecs::modify<Pos>(item, [](auto &pos) { pos.x = 1.0f; });
    (void)componeng::ecs::get<Vel>(item);
    ++count;
  }
  EXPECT_EQ(count, 3);
  EXPECT_EQ(versionOf(archs[1], reg, pos), posBefore + 1);
  EXPECT_EQ(versionOf(archs[1], reg, vel), velBefore);
  EXPECT_EQ(rowVersionOf(archs[1], reg, pos, 1), row1Before);
}

TEST(QueryAccessTest, RangeForSkipsEmptyArchetypes) {
  componeng::ecs::ComponentRegistry reg = makeRegistry();
  auto archs = makeArchetypes(reg);
  archs[0].removeEntityAtRow(1);
  archs[0].removeEntityAtRow(0); // first matching archetype is now empty

  auto q = componeng::ecs::Query<>(archs, ARCHETYPE_COUNT, reg).with<Pos>();
  int count = 0;
  for (auto item : q) {
    (void)componeng::ecs::get<Pos>(item);
    ++count;
  }
  EXPECT_EQ(count, 3);
}

// --- Chunks -----------------------------------------------------------------

TEST(QueryChunkTest, EachChunkVisitsEveryNonEmptyArchetypeOnce) {
  componeng::ecs::ComponentRegistry reg = makeRegistry();
  auto archs = makeArchetypes(reg);
  archs[0].removeEntityAtRow(1);
  archs[0].removeEntityAtRow(0); // empty: must not be visited

  std::vector<size_t> sizes;
  std::vector<componeng::ecs::ArchetypeID> ids;
  componeng::ecs::Query<>(archs, ARCHETYPE_COUNT, reg)
      .with<Pos>()
      .eachChunk([&](const auto &chunk) {
        sizes.push_back(chunk.size());
        ids.push_back(chunk.archetypeId());
        EXPECT_EQ(chunk.begin(), 0u);
        EXPECT_EQ(chunk.end(), chunk.size());
      });

  EXPECT_EQ(sizes, (std::vector<size_t>{2, 1}));
  EXPECT_EQ(ids, (std::vector<componeng::ecs::ArchetypeID>{1, 2}));
}

TEST(QueryChunkTest, GetSetAndModifyAreRowIndexedAndConstReads) {
  componeng::ecs::ComponentRegistry reg = makeRegistry();
  auto archs = makeArchetypes(reg);

  componeng::ecs::Query<>(archs, ARCHETYPE_COUNT, reg)
      .with<Pos, Vel>()
      .eachChunk([&](const auto &chunk) {
        static_assert(
            std::is_same_v<decltype(componeng::ecs::data<Pos>(chunk)), const Pos *>);
        static_assert(
            std::is_same_v<decltype(componeng::ecs::get<Vel>(chunk, 0)), const Vel &>);
        static_assert(std::is_void_v<decltype(componeng::ecs::set<Pos>(
                          chunk, 0, Pos{}))>);
        static_assert(std::is_void_v<decltype(componeng::ecs::modify<Pos>(
                          chunk, 0, [](auto &) {}))>);
        const Pos *pos = componeng::ecs::data<Pos>(chunk);
        for (size_t row = chunk.begin(); row < chunk.end(); ++row) {
          (void)pos[row];
          componeng::ecs::modify<Pos>(chunk, row, [&](auto &position) {
            position.x = static_cast<float>(chunk.entity(row));
          });
        }
      });

  float sum = 0.0f;
  componeng::ecs::Query<>(archs, ARCHETYPE_COUNT, reg)
      .with<Pos, Vel>()
      .eachWithEntity(
          [&](componeng::ecs::EntityID e, auto item) {
            EXPECT_FLOAT_EQ(componeng::ecs::get<Pos>(item).x, static_cast<float>(e));
            sum += componeng::ecs::get<Pos>(item).x;
          });
  EXPECT_FLOAT_EQ(sum, 2 + 3 + 4);
}

TEST(QueryChunkTest, ChunkReportsColumnAndRowVersions) {
  componeng::ecs::ComponentRegistry reg = makeRegistry();
  auto archs = makeArchetypes(reg);

  componeng::ecs::ColumnVersion seen = 0;
  RowVersion rowSeen = 0;
  componeng::ecs::Query<>(archs, ARCHETYPE_COUNT, reg)
      .with<Pos>()
      .exclude<Vel>()
      .eachChunk([&](const auto &chunk) {
        seen = componeng::ecs::version<Pos>(chunk);
        rowSeen = componeng::ecs::rowVersion<Pos>(chunk, 0);
      });
  EXPECT_EQ(seen, archs[0].columnVersion(reg.getComponentID<Pos>()));
  EXPECT_EQ(rowSeen, archs[0].rowVersion(reg.getComponentID<Pos>(), 0));
}

TEST(QueryChunkTest, ReadChunkLeavesVersionsAlone) {
  componeng::ecs::ComponentRegistry reg = makeRegistry();
  auto archs = makeArchetypes(reg);
  const auto pos = reg.getComponentID<Pos>();
  const auto vel = reg.getComponentID<Vel>();

  const auto posBefore = archs[1].columnVersion(pos);
  const auto velBefore = archs[1].columnVersion(vel);
  const auto rowBefore = archs[1].rowVersion(pos, 0);
  componeng::ecs::Query<>(archs, ARCHETYPE_COUNT, reg)
      .with<Pos, Vel>()
      .eachChunk([](const auto &chunk) {
        for (size_t row = chunk.begin(); row < chunk.end(); ++row) {
          (void)componeng::ecs::get<Pos>(chunk, row);
          (void)componeng::ecs::get<Vel>(chunk, row);
        }
      });
  EXPECT_EQ(archs[1].columnVersion(pos), posBefore);
  EXPECT_EQ(archs[1].columnVersion(vel), velBefore);
  EXPECT_EQ(archs[1].rowVersion(pos, 0), rowBefore);
}

TEST(QueryChunkTest, ParallelChunksCoverEveryRowExactlyOnce) {
  componeng::ecs::ComponentRegistry reg;
  reg.registerComponent<Pos>();
  std::array<componeng::ecs::Archetype, componeng::ecs::MAX_ARCHETYPES> archs;
  componeng::ecs::Signature sig;
  sig.set(reg.getComponentID<Pos>());
  archs[0].init(sig, reg);
  constexpr size_t kRows = 1003; // not a multiple of any chunk size
  for (size_t i = 0; i < kRows; ++i)
    archs[0].addEntity(static_cast<componeng::ecs::EntityID>(i));

  // Column memory starts uninitialised, so zero it first.
  componeng::ecs::Query<>(archs, 1, reg).with<Pos>().each([](auto item) {
    componeng::ecs::modify<Pos>(item, [](auto &pos) { pos.x = 0.0f; });
  });

  const auto pos = reg.getComponentID<Pos>();
  const auto before = archs[0].columnVersion(pos);

  componeng::ecs::ThreadPool pool(4);
  componeng::ecs::Query<>(archs, 1, reg)
      .with<Pos>()
      .eachChunkParallel(pool, [](const auto &chunk) {
        for (size_t row = chunk.begin(); row < chunk.end(); ++row)
          componeng::ecs::modify<Pos>(chunk, row,
                                      [](auto &pos) { pos.x += 1.0f; });
      });

  EXPECT_EQ(archs[0].columnVersion(pos), before + 1);
  size_t visited = 0;
  componeng::ecs::Query<>(archs, 1, reg).with<Pos>().each([&](auto item) {
    ++visited;
    EXPECT_FLOAT_EQ(componeng::ecs::get<Pos>(item).x, 1.0f);
  });
  EXPECT_EQ(visited, kRows);
}
