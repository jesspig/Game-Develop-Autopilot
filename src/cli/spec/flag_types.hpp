#pragma once

#include <cstddef>
#include <string_view>

namespace gda {
namespace cli {
namespace spec {

enum class FlagType { kString, kNumber, kBoolean };

struct FlagMigrationSpec {
  std::string_view from;
  std::string_view to;
  std::string_view reason;
};

inline constexpr FlagMigrationSpec kFlagMigrations[] = {
    FlagMigrationSpec{"--json", "--format json", "one output format flag"},
    FlagMigrationSpec{"--force", "--confirm", "one confirmation gate"},
};
inline constexpr std::size_t kFlagMigrationCount = 2;

}  // namespace spec
}  // namespace cli
}  // namespace gda
