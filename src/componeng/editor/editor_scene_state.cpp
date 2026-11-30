#include "componeng/editor/editor_scene_state.hpp"

#include "componeng/utils/utils.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdio>
#include <utility>

namespace componeng::editor {
namespace {
constexpr std::size_t kMaxLogLines = 200;
}

EditorSceneState::EditorSceneState() {
  currentPath = utils::Utils::getAssetPath("assets/scenes/scene.json");
  setPathBuffer(currentPath);
}

void EditorSceneState::queue(SceneCommandType type, std::string path) {
  if (type == SceneCommandType::Save && path.empty()) {
    path = currentPath;
  }
  m_pending = SceneCommand{type, std::move(path)};
}

SceneCommand EditorSceneState::takePending() {
  SceneCommand command = m_pending;
  m_pending = SceneCommand{};
  return command;
}

void EditorSceneState::openPathPopup(ScenePathPopupMode mode,
                                     const std::string &path) {
  popupMode = mode;
  setPathBuffer(path);
  pathPopupRequested = true;
}

void EditorSceneState::openAbout() {
  aboutPopupRequested = true;
}

void EditorSceneState::setPathBuffer(const std::string &path) {
  const std::size_t count = std::min(path.size(), pathBuffer.size() - 1);
  std::snprintf(pathBuffer.data(), pathBuffer.size(), "%.*s",
                static_cast<int>(count), path.data());
}

void EditorSceneState::appendLog(std::string message) {
  m_log.push_back(std::move(message));
  if (m_log.size() > kMaxLogLines) {
    m_log.erase(m_log.begin(),
                m_log.begin() +
                    static_cast<std::ptrdiff_t>(m_log.size() - kMaxLogLines));
  }
}

} // namespace componeng::editor
