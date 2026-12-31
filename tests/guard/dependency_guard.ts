import assert from "node:assert/strict";
import fs from "node:fs";
import path from "node:path";
import { ROOT, decodeUtf8Strict, relOf, walkFiles } from "./guard_support";

const trees = ["src", "cmake", "csharp_bridge", "devtools", "scripts", "tools", "tests", ".github", "skills", ".agents/skills"];
const retired = /(?:^|\/)(?:[^/]+\.py|pyproject\.toml|uv\.lock|\.python-version|\.mcp\.json)$/i;
const build = /\buv\s+run\b|\bpython(?:3(?:\.\d+)?)?\s+\S*main\.py\b|find_package\s*\(\s*Python3\b|\bGDA_PYTHON_EXECUTABLE\b|actions\/setup-python|\bPYTHONUTF8\b/i;
const protocol = /\bmcp\s*::|\bmcp-cpp-sdk\b|\bmcp\/JsonValue\.hpp|\bmcpServers\b|\bmcp-jsonrpc\b|\bMCP-Protocol-Version\b|\bendpoints\.(?:mcp|api)\b|\bMcp(?:Server|Client|Transport|HttpShim|JsonValue)\b/i;
const retiredTool = /GDA_TOOL_CLASS|tool_input_schema|tools\/(?:base\/|tool_decl\.hpp)|\b(?:ToolSpec|ToolRegistry|ToolCatalog|SpecTool)\b/;

function check(file: string, text: string): string | undefined {
  if (retired.test(file)) return "retired dependency file";
  if (file.startsWith("src/tools/")) return "retired tool source";
  if (file.startsWith("src/") && retiredTool.test(text)) return "retired tool dependency";
  if (build.test(text)) return "Python build dependency";
  if (!file.startsWith("tests/") && protocol.test(text)) return "retired protocol dependency";
}

if (process.argv.includes("--self-test")) {
  for (const [file, text] of [
    ["main.py", ""], ["uv.lock", ""], [".mcp.json", ""], ["ci.yml", "actions/setup-python"],
    ["CMakeLists.txt", "find_package(Python3)"], ["src/x.cpp", "mcp :: JsonValue"],
    ["src/x.hpp", "#include <mcp/JsonValue.hpp>"], ["src/tools/x.hpp", "GDA_TOOL_CLASS_SIDE"],
    ["src/tools/schema_old_ops.cpp", ""], ["src/tools/x.cpp", "tool_input_schema"],
  ]) assert(check(file, text), file + text);
  assert(check("src/composition/engine.cpp", "ToolSpec::builder()"));
  assert(check("src/core/server_context.hpp", '#include "tools/base/dispatch.hpp"'));
  assert.equal(check("src/runtime/debugger_ops.cpp", ""), undefined);
  assert.equal(check("src/composition/godot_internal.hpp", ""), undefined);
} else {
  const files = fs.readdirSync(ROOT, { withFileTypes: true })
    .filter(entry => entry.isFile()).map(entry => path.join(ROOT, entry.name));
  for (const tree of trees) files.push(...walkFiles(path.join(ROOT, tree)));
  for (const absolute of files) {
    const file = relOf(absolute);
    if (file === "tests/guard/dependency_guard.ts") continue;
    if (!retired.test(file) && !/\.(?:c|cc|cpp|cxx|h|hpp|cs|gd|ts|js|mjs|sh|ps1|bat|cmd|cmake|ya?ml|json|toml|in)$|(?:^|\/)CMakeLists\.txt$|^\.gitmodules$/i.test(file)) continue;
    const issue = check(file, retired.test(file) ? "" : decodeUtf8Strict(fs.readFileSync(absolute)));
    if (issue) {
      console.error(`${file}: ${issue}`);
      process.exitCode = 1;
    }
  }
}
