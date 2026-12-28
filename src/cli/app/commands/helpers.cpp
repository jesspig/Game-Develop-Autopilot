#include "app/commands/helpers.hpp"

#include <cerrno>
#include <cmath>
#include <cstdlib>
#include <limits>
#include <string>
#include <vector>

#include "services/gcp/request.hpp"

namespace gda {
namespace cli {
namespace app {
int seconds_to_millis(const std::string& text, int fallback_millis) {
  if (text.empty()) return fallback_millis;
  errno = 0;
  char* end = nullptr;
  const double seconds = std::strtod(text.c_str(), &end);
  if (end == nullptr || *end != '\0' || errno == ERANGE ||
      !std::isfinite(seconds) || !(seconds > 0.0)) {
    return fallback_millis;
  }
  const double millis = seconds * 1000.0;
  constexpr double kMaxMillis = std::numeric_limits<int>::max() / 5;
  if (!(millis <= kMaxMillis)) return fallback_millis;
  return static_cast<int>(millis);
}

target::TargetSelector selector_from(const spec::OptionsView& options) {
  target::TargetSelector selector;
  options.option_text("id", selector.id);
  options.option_text("project", selector.project);
  options.option_text("socketText", selector.socket_text);
  return selector;
}

target::TargetSelector selector_from(const spec::OptionsView* options) {
  if (options == nullptr) return target::TargetSelector();
  return selector_from(*options);
}

int request_timeout_millis(const spec::OptionsView& options) {
  std::string text;
  options.option_text("timeoutText", text);
  return seconds_to_millis(text, 30000);
}

int wait_timeout_millis(const spec::OptionsView& options) {
  std::string text;
  options.option_text("waitText", text);
  if (!text.empty() && text != "true") {
    const int millis = seconds_to_millis(text, 0);
    if (millis > 0) return millis;
  }
  return text == "0" ? 0 : request_timeout_millis(options);
}

int auth_timeout_millis(const spec::OptionsView& options) {
  std::string text;
  options.option_text("authTimeoutText", text);
  return seconds_to_millis(text, 1000);
}

std::string native_identity(const target::ResolvedTarget& target) {
  if (!target.instance_id.empty()) return target.instance_id;
  if (target.has_record) return target.record.instance_id;
  return std::string();
}

std::vector<services::gcp::RequestParam> encode_json_object_params(const model::JsonValue& args) {
  std::vector<services::gcp::RequestParam> params;
  for (const model::JsonValue::Member& member : args.members()) {
    services::gcp::RequestParam param;
    param.key = member.first;
    if (member.second.is_string()) {
      param.value = member.second.as_string();
    } else {
      param.value = member.second.dump_compact();
    }
    params.push_back(param);
  }
  return params;
}

}  // namespace app
}  // namespace cli
}  // namespace gda