#include <gtest/gtest.h>

#include <string>

#include "model/envelope.hpp"
#include "model/exit_codes.hpp"
#include "model/json_parse.hpp"
#include "model/json_value.hpp"

using gda::cli::model::EnvelopeMeta;
using gda::cli::model::ExitCode;
using gda::cli::model::JsonValue;

TEST(EnvelopeContract, CompactSuccessBytesAreFrozen) {
  EnvelopeMeta meta;
  JsonValue data = JsonValue::object();
  data.set("version", JsonValue::string("0.4.2"));
  const JsonValue envelope =
      gda::cli::model::success_envelope("--version", std::move(data), meta, JsonValue::array());
  const std::string bytes = gda::cli::model::render_json(envelope, false);
  EXPECT_EQ(bytes,
            "{\"schema_version\":1,\"ok\":true,\"command\":\"--version\",\"data\":{\"version\":\"0.4.2\"},"
            "\"error\":null,\"meta\":{\"request_id\":\"\",\"instance_id\":\"\",\"project\":\"\","
            "\"duration_ms\":0},\"warnings\":[]}");
  EXPECT_EQ(bytes.find('\r'), std::string::npos);
  EXPECT_EQ(bytes.find('\n'), std::string::npos);
}

TEST(EnvelopeContract, PrettySuccessBytesAreFrozen) {
  EnvelopeMeta meta;
  const JsonValue envelope =
      gda::cli::model::success_envelope("editor.list", JsonValue::array(), meta, JsonValue::array());
  EXPECT_EQ(gda::cli::model::render_json(envelope, true),
            "{\n  \"schema_version\": 1,\n  \"ok\": true,\n  \"command\": \"editor.list\",\n"
            "  \"data\": [],\n  \"error\": null,\n  \"meta\": {\n    \"request_id\": \"\",\n"
            "    \"instance_id\": \"\",\n    \"project\": \"\",\n    \"duration_ms\": 0\n  },\n"
            "  \"warnings\": []\n}");
}

TEST(EnvelopeContract, TransportFailureBytesAreFrozen) {
  EnvelopeMeta meta;
  const JsonValue envelope = gda::cli::model::failure_envelope(
      "editor.status", ExitCode::kTransport, "no running Game Develop Autopilot instance", false, "start the editor",
      nullptr, meta);
  EXPECT_EQ(gda::cli::model::render_json(envelope, false),
            "{\"schema_version\":1,\"ok\":false,\"command\":\"editor.status\",\"data\":null,"
            "\"error\":{\"code\":\"TRANSPORT_FAILURE\",\"message\":\"no running Game Develop Autopilot instance\","
            "\"retryable\":true,\"request_sent\":false,\"suggestion\":\"start the editor\"},"
            "\"meta\":{\"request_id\":\"\",\"instance_id\":\"\",\"project\":\"\",\"duration_ms\":0},"
            "\"warnings\":[]}");
}

TEST(EnvelopeContract, HardcodedFallbackParses) {
  JsonValue parsed;
  std::string error;
  EXPECT_TRUE(gda::cli::model::parse_json(gda::cli::model::hardcoded_failure_envelope(), parsed, error)) << error;
  EXPECT_EQ(parsed.find("ok")->as_boolean(), false);
}

TEST(EnvelopeContract, FieldProjectionKeepsRequestedKeys) {
  using gda::cli::model::project_fields;
  JsonValue value = JsonValue::object();
  value.set("name", JsonValue::string("Root"));
  value.set("position", JsonValue::object());
  value.set("visible", JsonValue::boolean(true));
  const JsonValue projected = project_fields(value, {"name", "visible"});
  EXPECT_EQ(projected.dump_compact(), "{\"name\":\"Root\",\"visible\":true}");
  EXPECT_EQ(project_fields(value, {"missing"}).dump_compact(), "{}");
  EXPECT_EQ(project_fields(JsonValue::string("Root"), {"name"}).dump_compact(), "\"Root\"");
}

TEST(EnvelopeContract, FieldProjectionAppliesToValueAndBatchResults) {
  using gda::cli::model::project_envelope_data;
  JsonValue value = JsonValue::object();
  value.set("name", JsonValue::string("Root"));
  value.set("position", JsonValue::object());
  JsonValue data = JsonValue::object();
  data.set("value", value);
  JsonValue envelope = gda::cli::model::success_envelope("get", data, EnvelopeMeta(), JsonValue::array());
  project_envelope_data(envelope, {"name"});
  EXPECT_EQ(envelope.find("data")->find("value")->dump_compact(), "{\"name\":\"Root\"}");
  EXPECT_EQ(envelope.find("schema_version")->as_number(), 1);
  JsonValue first = JsonValue::object();
  first.set("ok", JsonValue::boolean(true));
  first.set("value", value);
  JsonValue results = JsonValue::array();
  results.push(first);
  JsonValue batch = JsonValue::object();
  batch.set("results", results);
  JsonValue batch_envelope = gda::cli::model::success_envelope("batch", batch, EnvelopeMeta(), JsonValue::array());
  project_envelope_data(batch_envelope, {"name"});
  const JsonValue& projected = batch_envelope.find("data")->find("results")->items()[0];
  EXPECT_EQ(projected.find("value")->dump_compact(), "{\"name\":\"Root\"}");
  EXPECT_NE(projected.find("ok"), nullptr);
}

TEST(EnvelopeContract, FieldProjectionFallsBackToDataObject) {
  using gda::cli::model::project_envelope_data;
  JsonValue data = JsonValue::object();
  data.set("commands", JsonValue::array());
  data.set("flags", JsonValue::array());
  JsonValue envelope = gda::cli::model::success_envelope("commands", data, EnvelopeMeta(), JsonValue::array());
  project_envelope_data(envelope, {"commands"});
  EXPECT_EQ(envelope.find("data")->dump_compact(), "{\"commands\":[]}");
}
