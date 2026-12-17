#ifndef GDA_TOOL_RUNTIME_ADAPTER_HPP
#define GDA_TOOL_RUNTIME_ADAPTER_HPP

#include "core/command_queue.hpp"
#include "core/control/tool_interfaces.hpp"
#include "tools/base/dispatch.hpp"
#include "tools/base/register_all.hpp"
#include "tools/base/tool_base.hpp"
#include "tools/base/tool_spec.hpp"
#include "tools/base/tool_surface.hpp"

#include <mutex>

namespace game_develop_autopilot {

class RegisteredToolRuntime final : public gda::control::ToolRuntime {
public:
  std::vector<gda::control::ToolDescription> descriptions() const override {
    const SurfacePtr surface = acquire_tool_surface();
    if (!surface || !surface->registry) {
      return {};
    }
    std::lock_guard<std::mutex> lock(descriptions_cache_mutex_);
    if (cached_surface_ == surface) {
      return cached_descriptions_;
    }
    std::vector<gda::control::ToolDescription> built;
    for (const std::shared_ptr<ToolBase> &tool : surface->registry->all_any()) {
      gda::control::ToolDescription description;
      const ToolMeta &meta = tool->meta();
      description.name = meta.name;
      description.description = meta.description;
      description.category = meta.category;
      description.tags = meta.tags;
      description.schema = tool->input_schema().Dump();
      description.flags = tool->tool_flags();
      const auto *spec_tool = dynamic_cast<const SpecTool *>(tool.get());
      if (spec_tool != nullptr) {
        const ToolSpec &spec = spec_tool->spec();
        description.side_effect = side_effect_name(spec.side_effect);
        description.risk = description.side_effect;
        for (const ParamSpec &param : spec.params) {
          description.param_types[param.name] = param.type;
        }
        for (const ToolAlias &alias : spec.aliases) {
          description.aliases.push_back(alias.name);
        }
      }
      built.push_back(std::move(description));
    }
    cached_surface_ = surface;
    cached_descriptions_ = built;
    return cached_descriptions_;
  }

  std::map<std::string, std::string> declared_param_types(
      const std::string &tool) const override {
    const SurfacePtr surface = acquire_tool_surface();
    if (!surface || !surface->param_types) {
      return {};
    }
    const auto found = surface->param_types->find(tool);
    if (found == surface->param_types->end()) {
      return {};
    }
    std::map<std::string, std::string> types;
    for (const auto &entry : found->second) {
      types.emplace(entry.first, entry.second);
    }
    return types;
  }

  std::vector<gda::control::CatalogEntry> catalog_entries() const override {
    const SurfacePtr surface = acquire_tool_surface();
    if (surface && surface->gcp_catalog) {
      return *surface->gcp_catalog;
    }
    std::vector<gda::control::CatalogEntry> entries;
    for (const gda::control::ToolDescription &description : descriptions()) {
      gda::control::CatalogEntry entry;
      entry.name = description.name;
      entry.description = description.description;
      entry.category = description.category;
      entry.tags = description.tags;
      entry.aliases = description.aliases;
      entry.mutating = (description.flags & tool_flags::kMutating) != 0;
      SideEffect effect = SideEffect::None;
      if (parse_side_effect(description.risk, effect)) {
        entry.high_risk = confirmation::required_for(effect);
      }
      entries.push_back(std::move(entry));
    }
    return entries;
  }

  game_develop_autopilot::util::JsonValue invoke(
      const std::string &name,
      const game_develop_autopilot::util::JsonValue &args,
      CommandQueue::Execution *execution = nullptr) override {
    game_develop_autopilot::util::JsonValue result =
        dispatch::call_handler(name, args, dispatch::capture_depth_context(), execution);
    if (dispatch::has_deferred_marker(result)) {
      result = dispatch::resolve_deferred_wait(name, std::move(result));
    }
    return result;
  }

  void install(CommandQueue &queue, int port) override {
    install_tool_handlers(queue, port, resolve_tool_surface());
  }

  void clear() override {
    dispatch::clear_handlers();
    clear_active_registry();
  }

  const char *surface_label() const override {
    const SurfacePtr surface = acquire_tool_surface();
    return surface && surface->surface_mode == "full" ? "full" : "meta";
  }

 private:
  mutable std::mutex descriptions_cache_mutex_;
  mutable SurfacePtr cached_surface_;
  mutable std::vector<gda::control::ToolDescription> cached_descriptions_;
};

} // namespace game_develop_autopilot

#endif
