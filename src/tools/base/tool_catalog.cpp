#include "tools/base/tool_catalog.hpp"

#include <algorithm>

namespace game_develop_autopilot {

void ToolCatalog::add_tool(const ToolInfo &info) {
  std::lock_guard<std::mutex> lock(mutex_);
  const bool is_new = tools_.find(info.name) == tools_.end();
  tools_[info.name] = info;
  if (is_new) {
    size_.fetch_add(1, std::memory_order_relaxed);
  }
}

std::optional<ToolInfo> ToolCatalog::get_tool(const std::string &name) const {
  std::lock_guard<std::mutex> lock(mutex_);
  auto it = tools_.find(name);
  if (it == tools_.end()) {
    auto alias = aliases_.find(name);
    if (alias == aliases_.end()) {
      return std::nullopt;
    }
    it = tools_.find(alias->second);
    if (it == tools_.end()) {
      return std::nullopt;
    }
  }
  return it->second;
}

std::vector<ToolInfo> ToolCatalog::get_all_tools() const {
  std::lock_guard<std::mutex> lock(mutex_);
  std::vector<ToolInfo> result;
  result.reserve(tools_.size());
  for (const auto &[_, info] : tools_) {
    result.push_back(info);
  }
  std::sort(result.begin(), result.end(),
            [](const ToolInfo &lhs, const ToolInfo &rhs) {
              return lhs.name < rhs.name;
            });
  return result;
}

void ToolCatalog::replace_tools(std::vector<ToolInfo> tools) {
  std::unordered_map<std::string, ToolInfo> replacement;
  replacement.reserve(tools.size());
  for (auto &info : tools) {
    replacement[info.name] = std::move(info);
  }
  std::lock_guard<std::mutex> lock(mutex_);
  tools_ = std::move(replacement);
  size_.store(tools_.size(), std::memory_order_relaxed);
  aliases_.clear();
}

void ToolCatalog::replace_aliases(
    std::unordered_map<std::string, std::string> aliases) {
  std::lock_guard<std::mutex> lock(mutex_);
  aliases_ = std::move(aliases);
}

std::vector<std::string> ToolCatalog::alias_names() const {
  std::lock_guard<std::mutex> lock(mutex_);
  std::vector<std::string> result;
  result.reserve(aliases_.size());
  for (const auto &[name, _] : aliases_) {
    result.push_back(name);
  }
  std::sort(result.begin(), result.end());
  return result;
}

std::vector<std::string> ToolCatalog::get_categories() const {
  std::lock_guard<std::mutex> lock(mutex_);
  std::vector<std::string> result;
  for (const auto &[_, info] : tools_) {
    if (std::find(result.begin(), result.end(), info.category) ==
        result.end()) {
      result.push_back(info.category);
    }
  }
  std::sort(result.begin(), result.end());
  return result;
}

size_t ToolCatalog::size() const {
  return size_.load(std::memory_order_relaxed);
}

} // namespace game_develop_autopilot
