#ifndef GDA_REGISTER_ALL_HPP
#define GDA_REGISTER_ALL_HPP

#include "core/command_queue.hpp"
#include "tools/base/tool_catalog.hpp"
#include "tools/base/tool_registry.hpp"
#include "tools/base/tool_surface.hpp"
#include "util/bm25_index.hpp"
#include <chrono>
#include <memory>
#include "util/json_value.hpp"
#include <string>

namespace game_develop_autopilot {

enum class ToolSurfaceMode { Meta, Full };

ToolSurfaceMode resolve_tool_surface();

std::shared_ptr<ToolRegistry> install_tool_handlers(CommandQueue &queue, int port,
    ToolSurfaceMode surface = ToolSurfaceMode::Meta);

bool tool_result_is_error(const game_develop_autopilot::util::JsonValue &result);

game_develop_autopilot::util::JsonValue tool_detail_for(const std::string &name, const SurfacePtr &surface);

game_develop_autopilot::util::JsonValue tool_detail_for(const std::string &name, ToolCatalog &catalog,
                               const std::shared_ptr<ToolRegistry> &registry);

void refresh_derived(const std::shared_ptr<const ToolRegistry>& registry,
                     ToolCatalog& catalog, Bm25Index& index);

void refresh_dynamic_tools();

std::shared_ptr<const ToolRegistry> get_active_registry();
void clear_active_registry();

} // namespace game_develop_autopilot

#endif
