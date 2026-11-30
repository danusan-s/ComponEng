#include "componeng/ui/editor_layout.hpp"

#include "componeng/core/profiling.hpp"

#include <gtest/gtest.h>

#include <utility>

namespace {

using componeng::ui::EditorLayout;
using componeng::ui::LayoutRect;
using componeng::ui::PanelSlot;

constexpr PanelSlot kAllSlots[] = {
    PanelSlot::LeftTop,       PanelSlot::LeftMiddle,  PanelSlot::LeftBottom,
    PanelSlot::LeftDebug,     PanelSlot::RightTop,    PanelSlot::RightBottom,
    PanelSlot::BottomConsole, PanelSlot::BottomCenter};

constexpr bool slotDrawn(PanelSlot slot) {
  return slot != PanelSlot::BottomCenter ||
         componeng::core::Profiling::kEnabled;
}

bool overlaps(const LayoutRect &a, const LayoutRect &b) {
  return a.x < b.x + b.width && b.x < a.x + a.width && a.y < b.y + b.height &&
         b.y < a.y + a.height;
}

TEST(EditorLayout, PanelsStayInsideWindowAndClearTheViewport) {
  const std::pair<int, int> sizes[] = {{1280, 720}, {1920, 1080}, {900, 600}};
  for (const auto &[width, height] : sizes) {
    const LayoutRect view = EditorLayout::viewport(width, height);
    ASSERT_GT(view.width, 0);
    ASSERT_GT(view.height, 0);

    for (PanelSlot slot : kAllSlots) {
      const LayoutRect panel = EditorLayout::panel(slot, width, height);
      const int index = static_cast<int>(slot);
      if (!slotDrawn(slot)) {
        EXPECT_EQ(panel.x, 0) << index;
        EXPECT_EQ(panel.y, 0) << index;
        EXPECT_EQ(panel.width, 0) << index;
        EXPECT_EQ(panel.height, 0) << index;
        continue;
      }
      EXPECT_GE(panel.x, 0) << index;
      EXPECT_GE(panel.y, 0) << index;
      EXPECT_GT(panel.width, 0) << index;
      EXPECT_GT(panel.height, 0) << index;
      EXPECT_LE(panel.x + panel.width, width) << index;
      EXPECT_LE(panel.y + panel.height, height) << index;
      EXPECT_FALSE(overlaps(view, panel)) << index;
    }
  }
}

TEST(EditorLayout, MenuBarSpaceIsReserved) {
  const int bar = EditorLayout::menuBarHeight();
  ASSERT_GT(bar, 0);
  EXPECT_GE(EditorLayout::viewport(1280, 720).y, bar);

  for (PanelSlot slot : kAllSlots) {
    const LayoutRect panel = EditorLayout::panel(slot, 1280, 720);
    if (!slotDrawn(slot)) {
      continue;
    }
    EXPECT_GE(panel.y, bar) << static_cast<int>(slot);
  }
}

TEST(EditorLayout, PanelsDoNotOverlapEachOther) {
  for (PanelSlot outer : kAllSlots) {
    if (!slotDrawn(outer))
      continue;
    for (PanelSlot inner : kAllSlots) {
      if (outer == inner || !slotDrawn(inner))
        continue;
      EXPECT_FALSE(overlaps(EditorLayout::panel(outer, 1280, 720),
                            EditorLayout::panel(inner, 1280, 720)))
          << static_cast<int>(outer) << " vs " << static_cast<int>(inner);
    }
  }
}

TEST(EditorLayout, BottomBarSitsBelowViewport) {
  const LayoutRect view = EditorLayout::viewport(1280, 720);
  const LayoutRect bar =
      EditorLayout::panel(PanelSlot::BottomConsole, 1280, 720);
  EXPECT_EQ(bar.x, view.x);
  EXPECT_LE(bar.x + bar.width, view.x + view.width);
  EXPECT_GE(bar.y, view.y + view.height);
}

TEST(EditorLayout, BottomBarSplitsBetweenConsoleAndProfiling) {
  const LayoutRect view = EditorLayout::viewport(1280, 720);
  const LayoutRect console =
      EditorLayout::panel(PanelSlot::BottomConsole, 1280, 720);
  const LayoutRect profiling =
      EditorLayout::panel(PanelSlot::BottomCenter, 1280, 720);

  if constexpr (!componeng::core::Profiling::kEnabled) {
    EXPECT_EQ(console.width, view.width);
    EXPECT_EQ(profiling.width, 0);
    return;
  }

  EXPECT_EQ(console.y, profiling.y);
  EXPECT_LT(console.x + console.width, profiling.x);
  EXPECT_FALSE(overlaps(console, profiling));
  EXPECT_EQ(profiling.x + profiling.width, view.x + view.width);
}

} // namespace
