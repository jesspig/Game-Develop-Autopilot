#ifndef GDA_INSTANCE_REGISTRY_HPP
#define GDA_INSTANCE_REGISTRY_HPP

#include <cstdint>
#include <string>
#include <vector>

#include "util/json_value.hpp"

#include "core/storage/project_store.hpp"

namespace game_develop_autopilot {

struct InstanceRecord {
  std::string instance_id;
  int port{0};
  int pid{0};
  std::string project_path;
  EndpointTable endpoints;
  std::string gda_home;
  int64_t started_at{0};
  std::string version;
};

game_develop_autopilot::util::JsonValue record_to_json(const InstanceRecord &record);
bool record_from_json(const game_develop_autopilot::util::JsonValue &doc, InstanceRecord &out);
bool record_from_json_text(const std::string &json_text, InstanceRecord &out);

class InstanceRegistry {
public:
  static bool write(const InstanceRecord &record);
  static bool remove(const std::string &instance_id, const std::string &project_path = "");
  static std::vector<InstanceRecord> list_all(const std::string &project_path = "");
};

} // namespace game_develop_autopilot

#endif