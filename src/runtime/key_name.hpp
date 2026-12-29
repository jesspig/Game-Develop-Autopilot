#pragma once

#include "util/input_guards.hpp"
#include <cstdint>
#include <string>
#include <unordered_map>

namespace game_develop_autopilot::runtime {

inline char ascii_upper(char c) {
  return (c >= 'a' && c <= 'z') ? static_cast<char>(c - 'a' + 'A') : c;
}

inline int64_t resolve_key_name_code(const std::string &name) {
  std::string u = name;
  for (auto &c : u)
    c = ascii_upper(c);
  if (u.rfind("KEY_", 0) == 0)
    u = u.substr(4);
  if (u.empty())
    return 0;

  if (u.size() == 1) {
    const char c = u[0];
    if ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9'))
      return static_cast<int64_t>(c);
    return 0;
  }

  static const std::unordered_map<std::string, int64_t> codes = {
    {"SPACE", 32},
    {"EXCLAM", 33},
    {"QUOTEDBL", 34},
    {"NUMBERSIGN", 35},
    {"DOLLAR", 36},
    {"PERCENT", 37},
    {"AMPERSAND", 38},
    {"APOSTROPHE", 39},
    {"PARENLEFT", 40},
    {"PARENRIGHT", 41},
    {"ASTERISK", 42},
    {"PLUS", 43},
    {"COMMA", 44},
    {"MINUS", 45},
    {"PERIOD", 46},
    {"SLASH", 47},
    {"COLON", 58},
    {"SEMICOLON", 59},
    {"LESS", 60},
    {"EQUAL", 61},
    {"GREATER", 62},
    {"QUESTION", 63},
    {"AT", 64},
    {"BRACKETLEFT", 91},
    {"BACKSLASH", 92},
    {"BRACKETRIGHT", 93},
    {"ASCIICIRCUM", 94},
    {"UNDERSCORE", 95},
    {"QUOTELEFT", 96},
    {"BRACELEFT", 123},
    {"BAR", 124},
    {"BRACERIGHT", 125},
    {"ASCIITILDE", 126},
    {"YEN", 165},
    {"SECTION", 167},
    {"ESCAPE", 4194305},
    {"TAB", 4194306},
    {"BACKTAB", 4194307},
    {"BACKSPACE", 4194308},
    {"ENTER", 4194309},
    {"KP_ENTER", 4194310},
    {"INSERT", 4194311},
    {"DELETE", 4194312},
    {"PAUSE", 4194313},
    {"PRINT", 4194314},
    {"SYSREQ", 4194315},
    {"CLEAR", 4194316},
    {"HOME", 4194317},
    {"END", 4194318},
    {"LEFT", 4194319},
    {"UP", 4194320},
    {"RIGHT", 4194321},
    {"DOWN", 4194322},
    {"PAGEUP", 4194323},
    {"PAGEDOWN", 4194324},
    {"SHIFT", 4194325},
    {"CTRL", 4194326},
    {"META", 4194327},
    {"ALT", 4194328},
    {"CAPSLOCK", 4194329},
    {"NUMLOCK", 4194330},
    {"SCROLLLOCK", 4194331},
    {"F1", 4194332},
    {"F2", 4194333},
    {"F3", 4194334},
    {"F4", 4194335},
    {"F5", 4194336},
    {"F6", 4194337},
    {"F7", 4194338},
    {"F8", 4194339},
    {"F9", 4194340},
    {"F10", 4194341},
    {"F11", 4194342},
    {"F12", 4194343},
    {"F13", 4194344},
    {"F14", 4194345},
    {"F15", 4194346},
    {"F16", 4194347},
    {"F17", 4194348},
    {"F18", 4194349},
    {"F19", 4194350},
    {"F20", 4194351},
    {"F21", 4194352},
    {"F22", 4194353},
    {"F23", 4194354},
    {"F24", 4194355},
    {"F25", 4194356},
    {"F26", 4194357},
    {"F27", 4194358},
    {"F28", 4194359},
    {"F29", 4194360},
    {"F30", 4194361},
    {"F31", 4194362},
    {"F32", 4194363},
    {"F33", 4194364},
    {"F34", 4194365},
    {"F35", 4194366},
    {"MENU", 4194370},
    {"HYPER", 4194371},
    {"HELP", 4194373},
    {"BACK", 4194376},
    {"FORWARD", 4194377},
    {"STOP", 4194378},
    {"REFRESH", 4194379},
    {"VOLUMEDOWN", 4194380},
    {"VOLUMEMUTE", 4194381},
    {"VOLUMEUP", 4194382},
    {"MEDIAPLAY", 4194388},
    {"MEDIASTOP", 4194389},
    {"MEDIAPREVIOUS", 4194390},
    {"MEDIANEXT", 4194391},
    {"MEDIARECORD", 4194392},
    {"HOMEPAGE", 4194393},
    {"FAVORITES", 4194394},
    {"SEARCH", 4194395},
    {"STANDBY", 4194396},
    {"OPENURL", 4194397},
    {"LAUNCHMAIL", 4194398},
    {"LAUNCHMEDIA", 4194399},
    {"KP_MULTIPLY", 4194433},
    {"KP_DIVIDE", 4194434},
    {"KP_SUBTRACT", 4194435},
    {"KP_PERIOD", 4194436},
    {"KP_ADD", 4194437},
    {"KP_0", 4194438},
    {"KP_1", 4194439},
    {"KP_2", 4194440},
    {"KP_3", 4194441},
    {"KP_4", 4194442},
    {"KP_5", 4194443},
    {"KP_6", 4194444},
    {"KP_7", 4194445},
    {"KP_8", 4194446},
    {"KP_9", 4194447},
    {"UNKNOWN", 8388607},
    {"RETURN", 4194309},
    {"CONTROL", 4194326},
  };
  auto it = codes.find(u);
  if (it != codes.end())
    return it->second;

  int64_t value = 0;
  if (u.size() <= 8 && util::parse_decimal_int64(u, value)) {
    if (value > 0 && value <= 0xFFFFFF)
      return value;
  }
  return 0;
}

}
