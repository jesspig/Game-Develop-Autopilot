#ifndef GDA_MODE_DETECTOR_HPP
#define GDA_MODE_DETECTOR_HPP

#include <godot_cpp/godot.hpp>

namespace game_develop_autopilot {

enum class RuntimeMode { Editor, Game, Unknown };

class ModeDetector {
public:
  static RuntimeMode detect();
  static bool is_editor();
};

} // namespace game_develop_autopilot

#endif
