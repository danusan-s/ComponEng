#pragma once

#include "componeng/core/profiling.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

namespace componeng::ui {

/** A rectangle in window coordinates, top-left origin (the ImGui convention).
 */
struct LayoutRect {
  int x = 0;
  int y = 0;
  int width = 0;
  int height = 0;
};

/** Slots of the fixed editor layout. The center is deliberately left empty:
 *  it is where the 3D view is rendered. */
enum class PanelSlot {
  LeftTop,       // entities
  LeftMiddle,    // editor actions
  LeftBottom,    // view controls
  LeftDebug,     // Debug Info: FPS and loose calls
  RightTop,      // inspector
  RightBottom,   // render options
  BottomConsole, // console; takes the whole bottom bar without profiling
  BottomCenter   // profiling tabs, beside the console when profiling is on
};

/**
 * @brief One source of truth for the editor layout.
 *
 * Panel windows and the 3D render viewport are both derived from the current
 * framebuffer size, so they cannot drift apart or overlap. Pure math: no ImGui
 * or render-device types here, so Window and DebugUI can share it.
 */
class EditorLayout {
public:
  /** Height reserved for ImGui's top menu bar, in window coordinates. */
  static constexpr int menuBarHeight() {
    return kMenuBarHeight;
  }

  /** The free center-top area, where the scene is rendered. */
  static LayoutRect viewport(int width, int height) {
    int left = 0;
    int right = 0;
    const int centerWidth = sideWidths(width, left, right);
    return {kMargin + left + kGap, kMenuBarHeight + kMargin, centerWidth,
            std::max(1, columnHeight(height) - bottomHeight(height) - kGap)};
  }

  /** The fixed rectangle for one panel. */
  static LayoutRect panel(PanelSlot slot, int width, int height) {
    int left = 0;
    int right = 0;
    sideWidths(width, left, right);
    const LayoutRect view = viewport(width, height);

    switch (slot) {
      case PanelSlot::LeftTop:
      case PanelSlot::LeftMiddle:
      case PanelSlot::LeftBottom:
      case PanelSlot::LeftDebug: {
        const Band band = leftBand(slot, height);
        return {kMargin, band.top, left, band.height};
      }
      case PanelSlot::RightTop:
      case PanelSlot::RightBottom: {
        const Band band = rightBand(slot, height);
        return {width - kMargin - right, band.top, right, band.height};
      }
      case PanelSlot::BottomConsole: {
        const LayoutRect bar = bottomBar(height, view);
        if constexpr (!core::Profiling::kEnabled)
          return bar; // nothing else lives in the bottom bar
        return {bar.x, bar.y, bar.width * 3 / 5, bar.height};
      }
      case PanelSlot::BottomCenter: {
        if constexpr (!core::Profiling::kEnabled)
          return {0, 0, 0, 0}; // never drawn in builds without profiling
        const LayoutRect bar = bottomBar(height, view);
        const int consoleWidth = bar.width * 3 / 5;
        return {bar.x + consoleWidth + kGap, bar.y,
                std::max(1, bar.width - consoleWidth - kGap), bar.height};
      }
    }
    return {kMargin, kMenuBarHeight + kMargin, left, columnHeight(height)};
  }

private:
  static constexpr int kMenuBarHeight = 28;
  static constexpr int kMargin = 10;
  static constexpr int kGap = 8;
  static constexpr int kLeftWidth = 280;
  static constexpr int kRightWidth = 320;
  static constexpr int kBottomHeight = 240;
  static constexpr int kMinCenter = 160;

  struct Band {
    int top;
    int height;
  };

  // Shrink the side columns on narrow windows, but always leave room for a
  // usable center viewport.
  static int sideWidths(int width, int &left, int &right) {
    left = kLeftWidth;
    right = kRightWidth;
    const int minimum = 2 * kMargin + 2 * kGap + left + right + kMinCenter;
    if (width < minimum) {
      const int room = std::max(0, width - 2 * kMargin - 2 * kGap - kMinCenter);
      const float scale =
          static_cast<float>(room) / static_cast<float>(left + right);
      left = std::max(40, static_cast<int>(std::lround(left * scale)));
      right = std::max(40, static_cast<int>(std::lround(right * scale)));
    }
    return std::max(1, width - 2 * kMargin - 2 * kGap - left - right);
  }

  static int columnHeight(int height) {
    return std::max(1, height - kMenuBarHeight - 2 * kMargin);
  }

  static LayoutRect bottomBar(int height, const LayoutRect &view) {
    const int barHeight = bottomHeight(height);
    return {view.x, height - kMargin - barHeight, view.width, barHeight};
  }

  static int bottomHeight(int height) {
    const int column = columnHeight(height);
    return std::min({kBottomHeight, std::max(80, column / 3),
                     std::max(1, column - kGap - 80)});
  }

  // Split a column into bands with the given relative weights. Boundary i is
  // rounded from a prefix sum so consecutive bands share exact edges.
  static Band band(int index, int count, const double *prefix, int top,
                   int bottom) {
    const int usable = std::max(1, bottom - top - (count - 1) * kGap);
    const auto edge = [&](int i) {
      if (i == count)
        return bottom;
      return top + static_cast<int>(std::lround(prefix[i] * usable)) + i * kGap;
    };
    const int from = edge(index);
    const int to = edge(index + 1);
    return {from, std::max(1, to - from - (index == count - 1 ? 0 : kGap))};
  }

  static Band leftBand(PanelSlot slot, int height) {
    static constexpr double kPrefix[] = {0.0, 0.40, 0.55, 0.70, 1.0};
    int index = 0;
    switch (slot) {
      case PanelSlot::LeftTop:
        index = 0;
        break;
      case PanelSlot::LeftMiddle:
        index = 1;
        break;
      case PanelSlot::LeftBottom:
        index = 2;
        break;
      case PanelSlot::LeftDebug:
        index = 3;
        break;
      default:
        break;
    }
    return band(index, 4, kPrefix, kMenuBarHeight + kMargin, height - kMargin);
  }

  static Band rightBand(PanelSlot slot, int height) {
    static constexpr double kPrefix[] = {0.0, 0.65, 1.0};
    const int index = slot == PanelSlot::RightBottom ? 1 : 0;
    return band(index, 2, kPrefix, kMenuBarHeight + kMargin, height - kMargin);
  }
};

} // namespace componeng::ui
