#pragma once

#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

namespace gda_test {

inline std::filesystem::path source_root() {
  return std::filesystem::absolute(std::filesystem::u8path(__FILE__)).lexically_normal()
      .parent_path().parent_path().parent_path();
}

inline std::string read_source(const std::filesystem::path &relative) {
  std::ifstream stream(source_root() / relative, std::ios::binary);
  return std::string(std::istreambuf_iterator<char>(stream), {});
}

} // namespace gda_test
