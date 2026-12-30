#include <gtest/gtest.h>

#include "util/json_value.hpp"

#include "composition/grammar.hpp"
#include "util/skill_gen.hpp"
#include <version.hpp>

#include <cstddef>
#include <set>
#include <sstream>
#include <string>
#include <vector>

namespace {

using namespace game_develop_autopilot::skill_gen;

constexpr size_t kSkillCount = 6;
constexpr size_t kSkillFileCount = 20;
const char *const kExpectedSkillNames[kSkillCount] = {
    "gda-bootstrap", "gda-command-composition",
    "gda-project-authoring", "gda-project-restructure", "gda-runtime-verification",
    "gda-safe-operations"};

bool is_word_char(char c) {
  return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
         (c >= '0' && c <= '9') || c == '_';
}

bool is_lower_alnum(char c) {
  return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9');
}

bool matches_skill_name(const std::string &name) {
  if (name.empty()) {
    return false;
  }
  size_t i = 0;
  if (!is_lower_alnum(name[i])) {
    return false;
  }
  while (i < name.size() && is_lower_alnum(name[i])) {
    ++i;
  }
  while (i < name.size()) {
    if (name[i] != '-') {
      return false;
    }
    ++i;
    if (i >= name.size() || !is_lower_alnum(name[i])) {
      return false;
    }
    while (i < name.size() && is_lower_alnum(name[i])) {
      ++i;
    }
  }
  return true;
}

bool starts_with(const std::string &text, const char *prefix) {
  return text.rfind(prefix, 0) == 0;
}

bool ends_with(const std::string &text, const char *suffix) {
  const std::string tail(suffix);
  return text.size() >= tail.size() &&
         text.compare(text.size() - tail.size(), tail.size(), tail) == 0;
}

char ascii_lower(char c) {
  return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
}

bool contains_ci_token(const std::string &text, const char *token) {
  const std::string needle(token);
  const size_t n = needle.size();
  if (n == 0 || text.size() < n) {
    return false;
  }
  for (size_t i = 0; i + n <= text.size(); ++i) {
    bool same = true;
    for (size_t k = 0; k < n; ++k) {
      if (ascii_lower(text[i + k]) != ascii_lower(needle[k])) {
        same = false;
        break;
      }
    }
    if (!same) {
      continue;
    }
    const bool left_ok = i == 0 || !is_word_char(text[i - 1]);
    const bool right_ok = i + n >= text.size() || !is_word_char(text[i + n]);
    if (left_ok && right_ok) {
      return true;
    }
  }
  return false;
}

bool contains_token(const std::string &text, const char *token) {
  const std::string needle(token);
  if (needle.compare(0, 2, "--") != 0) {
    return text.find(needle) != std::string::npos;
  }
  size_t pos = 0;
  while (pos < text.size()) {
    const size_t at = text.find(needle, pos);
    if (at == std::string::npos) {
      return false;
    }
    const size_t after = at + needle.size();
    if (after < text.size() &&
        (is_lower_alnum(text[after]) || text[after] == '-')) {
      pos = at + 1;
      continue;
    }
    return true;
  }
  return false;
}

bool is_skill_aux_path(const std::string &path) {
  if (starts_with(path, "references/") || starts_with(path, "assets/")) {
    return ends_with(path, ".md");
  }
  return starts_with(path, "scripts/") && ends_with(path, ".mjs");
}

TEST(SkillGenTest, AllSkillsPresent) {
  const std::vector<SkillSpec> skills = all_skills();
  ASSERT_EQ(skills.size(), kSkillCount);

  std::set<std::string> expected(kExpectedSkillNames,
                                 kExpectedSkillNames + kSkillCount);
  std::set<std::string> actual;
  for (const SkillSpec &spec : skills) {
    actual.insert(spec.name);
    EXPECT_TRUE(expected.count(spec.name) > 0)
        << "unexpected skill name: " << spec.name;
  }
  for (const char *name : kExpectedSkillNames) {
    EXPECT_TRUE(actual.count(name) > 0) << "missing skill: " << name;
  }
}

TEST(SkillGenTest, SkillNamesFollowSpecRules) {
  for (const SkillSpec &spec : all_skills()) {
    EXPECT_FALSE(spec.name.empty()) << "empty skill name";
    EXPECT_LE(spec.name.size(), size_t{64}) << "name too long: " << spec.name;
    EXPECT_TRUE(matches_skill_name(spec.name))
        << "name violates ^[a-z0-9]+(-[a-z0-9]+)*$: " << spec.name;
    EXPECT_EQ(skill_file_path(spec.name, "SKILL.md"),
              ".agents/skills/" + spec.name + "/SKILL.md")
        << spec.name;
  }
}

TEST(SkillGenTest, SkillFilePathRejectsTraversalAndAbsoluteInputs) {
  EXPECT_TRUE(skill_file_path("../..", "outside.txt").empty());
  EXPECT_TRUE(skill_file_path("gda-bootstrap", "../../outside").empty());
  EXPECT_TRUE(skill_file_path("gda-bootstrap", "/etc/passwd").empty());
  EXPECT_TRUE(skill_file_path("gda-bootstrap", "references\\..\\secret").empty());
  EXPECT_EQ(skill_file_path("gda-bootstrap", "references/ref.md"),
            ".agents/skills/gda-bootstrap/references/ref.md");
}

TEST(SkillGenTest, DescriptionsValid) {
  for (const SkillSpec &spec : all_skills()) {
    EXPECT_FALSE(spec.description.empty()) << "empty description: " << spec.name;
    EXPECT_LE(spec.description.size(), size_t{1024})
        << "description too long: " << spec.name;
  }
}

TEST(SkillGenTest, FilesLayout) {
  for (const SkillSpec &spec : all_skills()) {
    ASSERT_FALSE(spec.files.empty()) << "no files: " << spec.name;
    EXPECT_EQ(spec.files[0].relative_path, "SKILL.md")
        << "files[0] must be SKILL.md: " << spec.name;
    for (size_t i = 1; i < spec.files.size(); ++i) {
      EXPECT_TRUE(is_skill_aux_path(spec.files[i].relative_path))
          << spec.name << ": file path must start with 'references/', 'assets/' or 'scripts/': "
          << spec.files[i].relative_path;
    }
    for (const SkillFile &file : spec.files) {
      EXPECT_FALSE(file.body.empty())
          << spec.name << "/" << file.relative_path << ": empty body";
      EXPECT_EQ(file.body.find("PLACEHOLDER"), std::string::npos)
          << spec.name << "/" << file.relative_path
          << ": body still contains PLACEHOLDER";
      EXPECT_EQ(file.body.find(")gda_skill\""), std::string::npos)
          << spec.name << "/" << file.relative_path
          << ": body contains raw string terminator sequence";
    }
  }
}

TEST(SkillGenTest, RenderedFrontmatterWellFormed) {
  for (const SkillSpec &spec : all_skills()) {
    ASSERT_FALSE(spec.files.empty()) << spec.name;
    const std::string rendered = render_skill_md(spec);

    EXPECT_EQ(rendered.rfind("---\n", 0), 0u)
        << spec.name << ": output must start with '---\\n'";
    EXPECT_NE(rendered.find("\nname: " + spec.name + "\n"), std::string::npos)
        << spec.name << ": missing 'name: <name>' line";
    EXPECT_NE(rendered.find("author: game-develop-autopilot"), std::string::npos)
        << spec.name << ": missing author line";
    const std::string version_line =
        "version: \"" + std::string(GDA_VERSION) + "\"";
    EXPECT_NE(rendered.find(version_line), std::string::npos)
        << spec.name << ": missing " << version_line << " line";

    const std::string plain_desc =
        "description: " + spec.description + "\n";
    const std::string quoted_desc =
        "description: \"" + spec.description + "\"\n";
    if (spec.description.find(": ") != std::string::npos) {
      EXPECT_NE(rendered.find(quoted_desc), std::string::npos)
          << spec.name << ": description containing ': ' must be quoted";
    } else {
      EXPECT_TRUE(rendered.find(plain_desc) != std::string::npos ||
                  rendered.find(quoted_desc) != std::string::npos)
          << spec.name << ": description line missing or altered";
    }

    const size_t metadata = rendered.find("metadata:");
    ASSERT_NE(metadata, std::string::npos) << spec.name;
    const size_t fm_end = rendered.find("\n---", metadata);
    ASSERT_NE(fm_end, std::string::npos)
        << spec.name << ": frontmatter must end with a second '---'";
    EXPECT_EQ(rendered.compare(fm_end, 6, "\n---\n\n"), 0)
        << spec.name << ": frontmatter closing '---' malformed";
    EXPECT_EQ(rendered.compare(fm_end + 6, spec.files[0].body.size(),
                               spec.files[0].body),
              0)
        << spec.name << ": SKILL.md body mismatch after frontmatter";
  }
}

TEST(SkillGenTest, SkillBooksDescribeCliDiscovery) {
  const std::vector<SkillSpec> all = all_skills();
  const SkillSpec *entry_skill = nullptr;
  for (const SkillSpec &spec : all) {
    if (spec.name == "gda-bootstrap") {
      entry_skill = &spec;
    }
  }
  ASSERT_NE(entry_skill, nullptr);
  ASSERT_FALSE(entry_skill->files.empty());
  const std::string &body = entry_skill->files[0].body;
  EXPECT_NE(body.find("gda --version"), std::string::npos);
  EXPECT_NE(body.find("gda commands --format json"), std::string::npos);
  EXPECT_NE(body.find("surface=composed"), std::string::npos);
  EXPECT_NE(body.find("aliases=[]"), std::string::npos);
  EXPECT_NE(body.find("gda driver list"), std::string::npos);
  EXPECT_NE(body.find("--confirm"), std::string::npos);
  EXPECT_NE(body.find("CONFIRMATION_REQUIRED"), std::string::npos);
  EXPECT_NE(body.find("request_sent=false"), std::string::npos);
}

TEST(SkillGenTest, CliChannelContract) {
  const std::vector<SkillSpec> skills = all_skills();
  for (const SkillSpec &spec : skills) {
    ASSERT_FALSE(spec.files.empty()) << spec.name;
    const std::string &body = spec.files[0].body;
    EXPECT_TRUE(body.find("Game Develop Autopilot") != std::string::npos ||
                contains_ci_token(body, "GDA"))
        << spec.name << ": SKILL.md must declare the Game Develop Autopilot (GDA) identity";
    if (spec.name == "gda-bootstrap") {
      EXPECT_TRUE(contains_ci_token(body, "gda"))
          << spec.name << ": SKILL.md must mention the gda CLI channel";
      EXPECT_NE(body.find("gda --version"), std::string::npos);
      EXPECT_NE(body.find("gda commands --format json"), std::string::npos);
    }
    for (const SkillFile &file : spec.files) {
      if (!ends_with(file.relative_path, ".md")) {
        continue;
      }
      EXPECT_EQ(file.body.find("curl -"), std::string::npos)
          << spec.name << "/" << file.relative_path;
      EXPECT_EQ(file.body.find("Invoke-WebRequest"), std::string::npos)
          << spec.name << "/" << file.relative_path;
      EXPECT_EQ(file.body.find("bunx"), std::string::npos)
          << spec.name << "/" << file.relative_path;
      EXPECT_EQ(file.body.find("9527"), std::string::npos)
          << spec.name << "/" << file.relative_path;
      EXPECT_EQ(file.body.find("gda serve"), std::string::npos)
          << spec.name << "/" << file.relative_path;
      EXPECT_EQ(file.body.find("gda api"), std::string::npos)
          << spec.name << "/" << file.relative_path;
      EXPECT_EQ(file.body.find("Allow write"), std::string::npos)
          << spec.name << "/" << file.relative_path;
    }
  }
}

TEST(SkillGenTest, SkillBooksCarryNoScriptBridge) {
  size_t total_files = 0;
  for (const SkillSpec &spec : all_skills()) {
    EXPECT_EQ(spec.description.find("gda.mjs"), std::string::npos)
        << spec.name << ": description must not mention the retired script bridge";
    for (const SkillFile &file : spec.files) {
      ++total_files;
      EXPECT_FALSE(ends_with(file.relative_path, ".mjs"))
          << spec.name << "/" << file.relative_path
          << ": skill books must not ship script files";
      EXPECT_EQ(file.body.find("gda.mjs"), std::string::npos)
          << spec.name << "/" << file.relative_path
          << ": skill books must not mention the retired script bridge";
    }
  }
  EXPECT_EQ(total_files, kSkillFileCount) << "embedded skill file count";
}

TEST(SkillGenTest, EverySkillHasSkillMd) {
  for (const SkillSpec &spec : all_skills()) {
    ASSERT_FALSE(spec.files.empty()) << "no files: " << spec.name;
    EXPECT_EQ(spec.files[0].relative_path, "SKILL.md")
        << "files[0] must be SKILL.md: " << spec.name;
    for (size_t i = 1; i < spec.files.size(); ++i) {
      EXPECT_TRUE(is_skill_aux_path(spec.files[i].relative_path))
          << spec.name << ": auxiliary file must be under references/ or assets/: "
          << spec.files[i].relative_path;
    }
  }
}

const char *const kMcpTokens[] = {
    "MCP", "Model Context Protocol", "mcp_url", "mcpServers",
    "godot://skills", "search_tools", "get_tool_detail",
    "list_categories", "resources/list", "resources/read", "prompts/list",
    "prompts/get", "tasks/get", "tasks/cancel", "resultType", "taskId",
    "--direct", "--transport", "--no-fallback", "--input", "--async"};

const char *const kDriftTokens[] = {
    "--process", "--docs", "0.4.x", "0.6.x", "0.4.0", "0.6.0"};

TEST(SkillGenTest, SkillBooksContainNoMcpContent) {
  for (const SkillSpec &spec : all_skills()) {
    for (const SkillFile &file : spec.files) {
      if (!ends_with(file.relative_path, ".md")) {
        continue;
      }
      for (const char *token : kMcpTokens) {
        EXPECT_FALSE(contains_token(file.body, token))
            << spec.name << "/" << file.relative_path << " mentions " << token;
      }
    }
  }
}

TEST(SkillGenTest, SkillBooksContainNoDriftFacts) {
  for (const SkillSpec &spec : all_skills()) {
    for (const SkillFile &file : spec.files) {
      if (!ends_with(file.relative_path, ".md")) {
        continue;
      }
      for (const char *token : kDriftTokens) {
        EXPECT_EQ(file.body.find(token), std::string::npos)
            << spec.name << "/" << file.relative_path << " mentions " << token;
      }
    }
  }
}

TEST(SkillGenTest, EntryCardCliOnlyContract) {
  const char *const required[] = {
      "gda --version", "gda commands --format json", "surface=composed",
      "aliases=[]", "gda driver list", "gda driver describe", "gda driver status",
      "--backend", "--args-file", "--confirm", "CONFIRMATION_REQUIRED",
      "request_sent=false", "gda get --scene --help", "gda --batch", "gda watch", "headless-first"};
  const std::vector<SkillSpec> all = all_skills();
  const SkillSpec *entry = nullptr;
  for (const SkillSpec &spec : all) {
    if (spec.name == "gda-bootstrap") {
      entry = &spec;
    }
  }
  ASSERT_NE(entry, nullptr);
  ASSERT_FALSE(entry->files.empty());
  const std::string &body = entry->files[0].body;
  for (const char *token : required) {
    EXPECT_NE(body.find(token), std::string::npos)
        << "entry card is missing CLI-only element: " << token;
  }
  size_t routing_rows = 0;
  size_t line_start = 0;
  while (line_start < body.size()) {
    const size_t line_end = body.find('\n', line_start);
    const std::string line = body.substr(line_start, line_end == std::string::npos ? std::string::npos : line_end - line_start);
    if (line.find("| ") != std::string::npos) {
      for (size_t index = 0; index + 1 < kSkillCount; ++index) {
        if (line.find(kExpectedSkillNames[index]) != std::string::npos) {
          ++routing_rows;
          break;
        }
      }
    }
    if (line_end == std::string::npos) {
      break;
    }
    line_start = line_end + 1;
  }
  EXPECT_GE(routing_rows, size_t{3}) << "entry card must route domains to references";
}

TEST(SkillGenTest, EmbeddedBatchExamplesUseNativeGrammar) {
  bool saw_binding = false;
  bool saw_reference = false;
  for (const auto &spec : all_skills()) {
    for (const auto &file : spec.files) {
      SCOPED_TRACE(spec.name + "/" + file.relative_path);
      std::istringstream lines(file.body);
      std::set<std::string> bindings;
      bool in_batch = false;
      for (std::string line; std::getline(lines, line);) {
        if (line == "```jsonl") {
          in_batch = true;
          bindings.clear();
          continue;
        }
        if (line == "```") in_batch = false;
        if (!in_batch) continue;
        SCOPED_TRACE(line);
        const auto args = game_develop_autopilot::util::JsonValue::Parse(line);
        ASSERT_TRUE(args.IsArray());
        ASSERT_GT(args.Size(), 0u);
        const auto *rule = gda::composition::find_rule(args[size_t{0}].GetString());
        ASSERT_NE(rule, nullptr);
        std::string binding;
        std::string dimension;
        bool confirmed = false;
        for (size_t i = 1; i < args.Size(); ++i) {
          const auto &flag = args[i].GetString();
          if (flag == "--confirm") {
            confirmed = true;
            continue;
          }
          ASSERT_TRUE(starts_with(flag, "--"));
          ASSERT_LT(++i, args.Size());
          const auto &value = args[i].GetString();
          if (rule->accepts_ref(flag.substr(2))) {
            EXPECT_TRUE(dimension.empty());
            dimension = flag.substr(2);
          }
          if (flag == "--memory") {
            EXPECT_EQ(bindings.count(value), 1u);
            saw_reference = true;
          }
          if (flag == "--as") {
            EXPECT_TRUE(gda::composition::valid_alias(value));
            binding = value;
          }
        }
        EXPECT_FALSE(dimension.empty());
        if (rule->requires_confirmation(dimension)) EXPECT_TRUE(confirmed);
        if (!binding.empty()) {
          EXPECT_TRUE(bindings.insert(binding).second);
          saw_binding = true;
        }
      }
      EXPECT_FALSE(in_batch);
    }
  }
  EXPECT_TRUE(saw_binding);
  EXPECT_TRUE(saw_reference);
}

} // namespace

#include "support/source_tree.hpp"

using game_develop_autopilot::skill_gen::SkillSpec;
using game_develop_autopilot::skill_gen::SkillFile;
using game_develop_autopilot::skill_gen::render_skill_md;

TEST(SkillGenTest, YamlUnsafeDescriptionsAreAlwaysQuoted) {
  const std::vector<std::string> unsafe = {"Use GDA #1", "trailing:", "true",
                                           "null", "123", "line1\nline2",
                                           "~"};
  for (const std::string &description : unsafe) {
    SkillSpec spec{"safe-name", description, {SkillFile{"SKILL.md", "# Body\n"}}};
    const std::string rendered = render_skill_md(spec);
    EXPECT_NE(rendered.find("description: \""), std::string::npos) << description;
    EXPECT_EQ(rendered.find("description: " + description + "\n"),
              std::string::npos) << description;
  }
}

TEST(SkillGenTest, InvalidNameIsRejectedByRender) {
  SkillSpec spec{"bad name: injected", "description",
                 {SkillFile{"SKILL.md", "# Body\n"}}};
  EXPECT_TRUE(render_skill_md(spec).empty());
}

TEST(SkillGenTest, GeneratedSkillSourceIncludesUtilityHeader) {
  const std::string source =
      gda_test::read_source("src/util/skill_content_generated.cpp");
  EXPECT_NE(source.find("#include <utility>"), std::string::npos);
}