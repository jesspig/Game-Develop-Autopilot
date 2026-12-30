#pragma once

#include <string>
#include <vector>

#include "app/commands/context.hpp"
#include "model/json_value.hpp"
#include "services/gcp/request.hpp"
#include "services/target/target.hpp"

namespace gda {
namespace cli {
namespace app {

target::TargetSelector selector_from(const spec::OptionsView& options);
target::TargetSelector selector_from(const spec::OptionsView* options);
int seconds_to_millis(const std::string& text, int fallback_millis);
int request_timeout_millis(const spec::OptionsView& options);
int wait_timeout_millis(const spec::OptionsView& options);
int auth_timeout_millis(const spec::OptionsView& options);
std::string native_identity(const target::ResolvedTarget& target);
std::vector<services::gcp::RequestParam> encode_json_object_params(const model::JsonValue& args);

}  // namespace app
}  // namespace cli
}  // namespace gda
