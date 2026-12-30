#include "util/skill_gen.hpp"

#include <utility>

#include <skill_content_embedded.h>

namespace game_develop_autopilot::skill_gen {

std::vector<SkillSpec> make_embedded_skills() {
  std::vector<SkillSpec> skills;
  skills.reserve(embedded::all().size());
  for (const auto &entry : embedded::all()) {
    SkillSpec spec;
    spec.name = entry.name;
    spec.description = entry.description;
    spec.files.reserve(entry.files.size());
    for (const auto &file : entry.files) {
      spec.files.push_back({file.path, file.body});
    }
    skills.push_back(std::move(spec));
  }
  return skills;
}

} // namespace game_develop_autopilot::skill_gen
