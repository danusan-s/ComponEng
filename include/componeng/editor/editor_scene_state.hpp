#pragma once

#include <array>
#include <string>
#include <vector>

namespace componeng::editor {

enum class SceneCommandType { None, New, Load, Save };
enum class ScenePathPopupMode { None, Load, SaveAs };

struct SceneCommand {
  SceneCommandType type = SceneCommandType::None;
  std::string path;
};

/** Editor-only state for File/help actions: the current scene path, a queued
 *  scene command, popup flags, and the console log. Menu callbacks only touch
 *  this resource; the ECS work happens in EditorSceneSystem after the menu is
 *  closed. */
class EditorSceneState {
public:
  EditorSceneState();

  void queue(SceneCommandType type, std::string path = {});
  SceneCommand takePending();

  void openPathPopup(ScenePathPopupMode mode, const std::string &path);
  void openAbout();
  void setPathBuffer(const std::string &path);
  void appendLog(std::string message);

  const std::vector<std::string> &log() const {
    return m_log;
  }

  std::string currentPath;
  ScenePathPopupMode popupMode = ScenePathPopupMode::None;
  std::array<char, 512> pathBuffer{};
  bool aboutPopupRequested = false;
  bool pathPopupRequested = false;

private:
  SceneCommand m_pending;
  std::vector<std::string> m_log;
};

} // namespace componeng::editor
