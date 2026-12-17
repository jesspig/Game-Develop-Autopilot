#ifndef GDA_TILEMAP_TOOLS_HPP
#define GDA_TILEMAP_TOOLS_HPP

#include "util/json_value.hpp"
#include <memory>
#include <string>
#include <vector>

#include "tools/domains/tilemap/tilemap_ops.hpp"
#include <tools/base/tool_spec.hpp>

namespace game_develop_autopilot {
namespace tilemap_tools {

namespace {

const std::vector<ParamSpec> kCreateTilemapParams = {
    {"name", "string", "TileMap node name (default: TileMap)", false},
    {"tile_size", "integer", "Tile size in pixels, sets the default TileSet tile_size (default: 16)", false},
    {"format", "integer", "Cell quadrant size in pixels (default: 16)", false},
    {"parent_path", "string", "Parent node path; omit to add at the scene root (errors when the scene has no root)", false},
};

const std::vector<ParamSpec> kSetTilemapCellsParams = {
    {"node_path", "string", "Path to the TileMap or TileMapLayer node", true},
    {"cells", "array", "Array of cells, each {\"x\":int,\"y\":int,\"source_id\":int,\"atlas_coords\":{\"x\":int,\"y\":int}} — source_id is required per entry. An entry with source_id -1 clears the cell. Use either cells or the from/to rect form", false},
    {"from", "object", "Inclusive first corner cell {x, y} for the rect form; corners are normalized internally", false},
    {"to", "object", "Inclusive opposite corner cell {x, y} for the rect form", false},
    {"source_id", "integer", "TileSet source ID for the rect form; required and >= 0 unless erase is true", false},
    {"atlas_coords", "object", "Atlas coords {x, y} for the rect form; required unless erase is true", false},
    {"alternative", "integer", "Alternative tile id for the rect form (default: 0)", false},
    {"erase", "boolean", "Clear every cell in the rect instead of placing tiles (default: false)", false},
    {"layer", "integer", "Tile layer index (default: 0); TileMapLayer nodes ignore it", false},
};

const std::vector<ParamSpec> kCreateTilemapTilesetParams = {
    {"name", "string", "Resource name used as the memory:// reference for later tools (default: TileSet)", false},
    {"tile_size", "integer", "Base tile size in pixels (default: 16)", false},
};

} // namespace

inline std::vector<std::unique_ptr<::game_develop_autopilot::ToolBase>> make_tools() {
  std::vector<std::unique_ptr<::game_develop_autopilot::ToolBase>> v;
  v.reserve(5);
  v.push_back(make_spec_tool(ToolSpec::builder()
      .name("create_tilemap")
      .desc("Create a TileMap node in the edited scene and attach a default TileSet with the given tile size. Optional name (default TileMap), tile_size in pixels (default 16), format (cell quadrant size, default 16) and parent_path (omit to add at the scene root). Returns class, name, path and object_id.")
      .category("TileMap")
      .tags({"tilemap", "create"})
      .side_effect(SideEffect::WritesScene)
      .flags(tool_flags::kNone | tool_flags::kSceneTarget)
      .params(kCreateTilemapParams)
      .handler(tilemap_ops::handle_create)
      .build()));
  v.push_back(make_spec_tool(ToolSpec::builder()
      .name("set_tilemap_cells")
      .desc("Set cells on a TileMap or TileMapLayer node in one call, in three forms. Single or batch: pass 'cells', an array of explicit cells. Rect: pass 'from' and 'to' inclusive corner cells (order does not matter) plus source_id/atlas_coords/alternative, or erase=true to clear the rect; the rect is capped at 100000 cells per call, so split bigger areas into chunks. Single cell: a cells array with one entry. An entry or rect with source_id -1 / erase clears cells. Invalid cell entries are skipped and reported via error plus warnings. Keep batches reasonably sized; generate big layouts programmatically with execute_script or code_execute. Returns set_count and layer for the cells form, or the rect metadata (set_count, from, to, width, height, undo) for the from/to form. Example: {\"node_path\": \"TileMap\", \"cells\": [{\"x\": 0, \"y\": 0, \"source_id\": 0, \"atlas_coords\": {\"x\": 0, \"y\": 0}}]} or {\"node_path\": \"TileMap\", \"from\": {\"x\": 0, \"y\": 0}, \"to\": {\"x\": 9, \"y\": 9}, \"source_id\": 0, \"atlas_coords\": {\"x\": 0, \"y\": 0}}.")
      .category("TileMap")
      .tags({"tilemap", "cell", "set", "batch", "fill", "rect", "single"})
      .side_effect(SideEffect::WritesScene)
      .flags(tool_flags::kNone | tool_flags::kSceneTarget)
      .params(kSetTilemapCellsParams)
      .handler(tilemap_ops::handle_set_cells)
      .raw_schema({})
      .examples({"{\"node_path\": \"TileMap\", \"cells\": [{\"x\": 0, \"y\": 0, \"source_id\": 0}]}",
       "{\"node_path\": \"TileMap\", \"from\": {\"x\": 0, \"y\": 0}, \"to\": {\"x\": 9, \"y\": 9}, \"source_id\": 0, \"atlas_coords\": {\"x\": 0, \"y\": 0}}"})
      .build()));
  v.push_back(make_spec_tool(ToolSpec::builder()
      .name("create_tilemap_tileset")
      .desc("Create a TileSet resource in memory and register it as memory://<name>; nothing is written to disk. Optional name (default TileSet) and tile_size in pixels (default 16). update_tileset (actions add_atlas_source, add_physics_layer, set_tile_collision) references it by name. Returns class, name, path and object_id.")
      .category("TileMap")
      .tags({"tileset", "create"})
      .side_effect(SideEffect::None)
      .flags(tool_flags::kNone)
      .params(kCreateTilemapTilesetParams)
      .handler(tilemap_ops::handle_tileset_create)
      .build()));
  return v;
}

} // namespace tilemap_tools
} // namespace game_develop_autopilot

#endif
