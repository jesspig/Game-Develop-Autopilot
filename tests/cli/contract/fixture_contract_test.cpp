#include <gtest/gtest.h>

#include "../../support/source_tree.hpp"

#include <fstream>
#include <string>
#include <vector>

#include "model/exit_codes.hpp"
#include "model/json_parse.hpp"
#include "model/json_value.hpp"
#include "platform/platform.hpp"
#include "services/target/plugin_index.hpp"

namespace {

using gda::cli::model::JsonValue;

std::string fixture_root() {
  const auto root = gda_test::source_root() / "tests/contract/fixtures";
  return std::filesystem::is_directory(root) ? root.u8string() : std::string();
}

bool load_fixture(const std::string& name, JsonValue& out, std::string& error) {
  const std::string path = gda::cli::platform::path_join(fixture_root(), name);
  std::string text;
  if (!gda::cli::platform::fs_read_file(path, text, error)) return false;
  std::string parse_error;
  if (!gda::cli::model::parse_json(text, out, parse_error) || !out.is_object()) {
    error = name + ": " + parse_error;
    return false;
  }
  return true;
}

std::string string_field(const JsonValue& value, const char* key) {
  const JsonValue* field = value.find(key);
  return field != nullptr && field->is_string() ? field->as_string() : std::string();
}

double number_field(const JsonValue& value, const char* key) {
  const JsonValue* field = value.find(key);
  return field != nullptr && field->is_number() ? field->as_number() : -1.0;
}

class FixtureContractTest : public ::testing::Test {
 protected:
  void SetUp() override {
    ASSERT_FALSE(fixture_root().empty()) << "contract fixtures not found";
  }
};

}  // namespace

TEST_F(FixtureContractTest, ProtocolFixtureMatchesTheContractConstants) {
  JsonValue protocol;
  std::string error;
  ASSERT_TRUE(load_fixture("protocol.json", protocol, error)) << error;
  EXPECT_EQ(static_cast<int>(number_field(protocol, "envelope_version")), 1);
  EXPECT_EQ(string_field(protocol, "cli_ipc_protocol"),
            std::string(gda::cli::services::target::kNativeIpcProtocol));
  EXPECT_EQ(static_cast<int>(number_field(protocol, "ipc_version")),
            gda::cli::services::target::kNativeIpcVersion);
  EXPECT_EQ(string_field(protocol, "ipc_protocol"), "gcp-native");
}

TEST_F(FixtureContractTest, ErrorCodeFixtureMatchesTheGcpExitMappings) {
  JsonValue codes;
  std::string error;
  ASSERT_TRUE(load_fixture("error_codes.json", codes, error)) << error;
  const std::vector<std::pair<int, int>>& mappings = gda::cli::model::gcp_exit_mappings();
  ASSERT_FALSE(mappings.empty());
  for (const std::pair<int, int>& mapping : mappings) {
    const JsonValue* fixture = codes.find(std::to_string(mapping.first));
    if (fixture == nullptr) continue;
    ASSERT_TRUE(fixture->is_number()) << mapping.first;
    EXPECT_EQ(static_cast<int>(fixture->as_number()), mapping.second) << mapping.first;
  }
}

TEST_F(FixtureContractTest, EnvelopeFixturesCarryTheSharedVersionAndIds) {
  JsonValue program_run;
  JsonValue result_ok;
  JsonValue result_error;
  JsonValue auth_request;
  JsonValue auth_response;
  JsonValue auth_reject;
  std::string error;
  ASSERT_TRUE(load_fixture("program_run.json", program_run, error)) << error;
  ASSERT_TRUE(load_fixture("result_ok.json", result_ok, error)) << error;
  ASSERT_TRUE(load_fixture("result_error.json", result_error, error)) << error;
  ASSERT_TRUE(load_fixture("auth_request.json", auth_request, error)) << error;
  ASSERT_TRUE(load_fixture("auth_response.json", auth_response, error)) << error;
  ASSERT_TRUE(load_fixture("auth_reject.json", auth_reject, error)) << error;
  EXPECT_EQ(string_field(result_ok, "request_id"), string_field(program_run, "id"));
  EXPECT_EQ(string_field(result_ok, "instance_id"), string_field(program_run, "instance_id"));
  EXPECT_EQ(string_field(result_error, "request_id"), string_field(program_run, "id"));
  EXPECT_EQ(string_field(program_run, "method"), "program.run");
  const JsonValue* params = program_run.find("params");
  ASSERT_NE(params, nullptr);
  ASSERT_TRUE(params->is_array());
  ASSERT_EQ(params->items().size(), 1u);
  const auto& param = params->items().front();
  ASSERT_EQ(string_field(param, "key"), "program");
  JsonValue program;
  ASSERT_TRUE(gda::cli::model::parse_json(string_field(param, "value"), program, error)) << error;
  ASSERT_NE(program.find("steps"), nullptr);
  EXPECT_TRUE(program.find("steps")->is_array());
  const JsonValue* auth_params = auth_request.find("params");
  ASSERT_NE(auth_params, nullptr);
  EXPECT_EQ(string_field(*auth_params, "gda_token"), "test-token");
  EXPECT_EQ(string_field(auth_response, "request_id"), string_field(auth_request, "id"));
  EXPECT_EQ(string_field(auth_response, "status"), "ok");
  EXPECT_EQ(string_field(auth_reject, "status"), "error");
  EXPECT_FALSE(string_field(auth_reject, "error_message").empty());
}
