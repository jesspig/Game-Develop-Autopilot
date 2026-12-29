import path from "node:path";

import {
  ROOT,
  decodeUtf8Strict,
  isDirectory,
  readBytes,
  relOf,
  toPosix,
  walkFiles,
} from "./guard_support";

const SRC = path.join(ROOT, "src");
const INCLUDE = /^\s*#\s*include\s*["<]([^">]+)[">]/;

const RULES = [
  {
    id: "core-executor-interface-only",
    area: /^src\/core\//,
    forbidden: /(?:^|\/)(?:tools\/|runtime\/|composition\/(?!executor\.hpp$))/,
  },
  {
    id: "cli-grammar-only",
    area: /^src\/cli\//,
    forbidden: /(?:^|\/)(?:tools\/|runtime\/|composition\/(?!grammar\.hpp$))/,
  },
  {
    id: "composition-engine-independent",
    area: /^src\/composition\/(?:grammar\.hpp|executor\.hpp|program\.[ch]pp)$/,
    forbidden: /(?:^|\/)(?:godot_cpp\/|tools\/|core\/|runtime\/|(?:engine|reflection|scripting|lifecycle|managed|runtime_ops|debugger_access)\.hpp$|composition\/(?!(?:grammar|executor|program)\.hpp$))/,
  },
];

type Violation = [string, string, number, string];

function readSource(file: string): string | null {
  try {
    return decodeUtf8Strict(readBytes(file));
  } catch {
    return null;
  }
}

function normalizeInclude(rel: string, include: string): string {
  const value = toPosix(include.replace(/\\/g, "/"));
  if (!value.startsWith(".")) return value;
  const base = path.posix.dirname(toPosix(rel)).split("/").filter((part) => part !== "" && part !== ".");
  for (const part of value.split("/")) {
    if (part === "" || part === ".") continue;
    if (part === "..") base.pop();
    else base.push(part);
  }
  return base.join("/");
}

function scanSource(rel: string, text: string): Violation[] {
  const violations: Violation[] = [];
  const lines = text.split(/\r?\n/);
  for (const rule of RULES) {
    if (!rule.area.test(rel)) continue;
    lines.forEach((line, index) => {
      const match = INCLUDE.exec(line);
      if (match === null) return;
      const normalized = normalizeInclude(rel, match[1]);
      if (!rule.forbidden.test(normalized)) return;
      violations.push([rule.id, rel, index + 1, match[1]]);
    });
  }
  return violations;
}

function scanAll(): Violation[] {
  if (!isDirectory(SRC)) return [];
  const violations: Violation[] = [];
  for (const file of walkFiles(SRC)) {
    if (!file.endsWith(".cpp") && !file.endsWith(".hpp") && !file.endsWith(".h")) continue;
    const rel = relOf(file);
    const text = readSource(file);
    if (text === null) { violations.push(["decode-failed", rel, 1, file]); continue; }
    violations.push(...scanSource(rel, text));
  }
  return violations;
}

function runSelfTests(): number {
  const fixtures: ReadonlyArray<readonly [string, string, number]> = [
    ["src/core/server_context.cpp", '#include "runtime/debugger_ops.hpp"', 1],
    ["src/core/server_context.cpp", '#include "runtime/debugger_access.hpp"', 1],
    ["src/core/server_context.hpp", '#include "composition/executor.hpp"', 0],
    ["src/core/control/service.hpp", '#include <composition/engine.hpp>', 1],
    ["src/cli/spec/invocation_plan.hpp", '#include "../../composition/grammar.hpp"', 0],
    ["src/cli/spec/invocation_plan.hpp", '#include "../../composition/engine.hpp"', 1],
    ["src/cli/backend.cpp", '#include "../composition/reflection.hpp"', 1],
    ["src/composition/program.cpp", '#include "composition/grammar.hpp"', 0],
    ["src/composition/program.cpp", '#include "engine.hpp"', 1],
    ["src/composition/executor.hpp", '#include <godot_cpp/classes/node.hpp>', 1],
    ["src/composition/grammar.hpp", '#include "core/server_context.hpp"', 1],
    ["src/composition/scripting.cpp", '#include "runtime/debugger_ops.hpp"', 0],
    ["src/core/server_context.cpp", 'const char* text = "composition/engine.hpp";', 0],
  ];
  for (const [rel, line, expected] of fixtures) {
    const hits = scanSource(rel, line).length;
    if (hits !== expected) {
      console.error(`self-test FAIL: ${rel} 期望 ${expected} 命中，实际 ${hits}: ${line}`);
      return 1;
    }
  }
  console.log("layering-guard self-test OK");
  return 0;
}

function main(): number {
  const args = process.argv.slice(2);
  if (args.length === 1 && args[0] === "--self-test") return runSelfTests();
  const violations = scanAll();
  if (violations.length > 0) {
    for (const [rule, rel, line, include] of violations) {
      console.log(`${rule}: ${rel}:${line}: ${include}`);
    }
    return 1;
  }
  console.log("layering-guard OK");
  return 0;
}

process.exitCode = main();
