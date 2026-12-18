#ifndef GDA_SCENE_DIRTY_TRACKER_HPP
#define GDA_SCENE_DIRTY_TRACKER_HPP

namespace game_develop_autopilot {
namespace scene_dirty_tracker {

void mark_scene_modified();
void clear_scene_modified();
bool is_current_scene_dirty();

} // namespace scene_dirty_tracker
} // namespace game_develop_autopilot

#endif
