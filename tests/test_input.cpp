#include "componeng/ecs/system.hpp"
#include "componeng/ecs/world.hpp"
#include "componeng/input/action_state.hpp"
#include "componeng/input/input_state.hpp"
#include "componeng/input/input_system.hpp"

#include "gtest/gtest.h"

using namespace componeng;

TEST(Input, ScrollIsConsumedOncePerFrame) {
  ecs::World world;
  world.setResource(input::InputState{});
  world.setResource(input::ActionState{});

  input::InputState &state = world.getResource<input::InputState>();
  state.current_state.scrollX = 1.5f;
  state.current_state.scrollY = -2.0f;

  input::InputBufferSystem buffer;
  buffer.onUpdate(ecs::SystemState{&world, 0.0f});

  EXPECT_FLOAT_EQ(state.getScrollX(), 0.0f);
  EXPECT_FLOAT_EQ(state.getScrollY(), 0.0f);
  EXPECT_FLOAT_EQ(state.previous_state.scrollX, 1.5f);
  EXPECT_FLOAT_EQ(state.previous_state.scrollY, -2.0f);
}
