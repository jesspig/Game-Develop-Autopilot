#ifndef GDA_TOOL_INTERFACES_HPP
#define GDA_TOOL_INTERFACES_HPP

#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "core/command_queue.hpp"
#include "core/control/catalog_service.hpp"
#include "util/json_value.hpp"
#include "util/tool_outcome.hpp"

namespace gda {
namespace control {

struct ToolDescription {
  std::string name;
  std::string schema;
  std::map<std::string, std::string> param_types;
  std::string side_effect;
  std::string risk;
  std::uint32_t flags = 0;
  std::string description;
  std::string category;
  std::vector<std::string> tags;
  std::vector<std::string> aliases;
};

class ToolDirectory {
public:
  virtual ~ToolDirectory() = default;
  virtual std::vector<ToolDescription> descriptions() const = 0;
  virtual std::map<std::string, std::string> declared_param_types(
      const std::string &tool) const {
    std::map<std::string, std::string> types;
    for (const ToolDescription &description : descriptions()) {
      if (description.name == tool) {
        return description.param_types;
      }
    }
    return types;
  }
  virtual std::vector<CatalogEntry> catalog_entries() const = 0;
};

class ToolInvoker {
public:
  virtual ~ToolInvoker() = default;
  virtual game_develop_autopilot::util::JsonValue invoke(const std::string &name,
                                                  const game_develop_autopilot::util::JsonValue &args,
                                                  game_develop_autopilot::CommandQueue::Execution *execution = nullptr) = 0;
};

class ToolRuntimeSetup {
public:
  virtual ~ToolRuntimeSetup() = default;
  virtual void install(game_develop_autopilot::CommandQueue &queue, int port) = 0;
  virtual void clear() = 0;
  virtual const char *surface_label() const = 0;
};

class ToolRuntime : public ToolDirectory, public ToolInvoker, public ToolRuntimeSetup {};

} // namespace control
} // namespace gda

#endif
