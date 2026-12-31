import fs from "node:fs";
import os from "node:os";
import path from "node:path";

import {
  ROOT,
  decodeUtf8Strict,
  escapeRegExp,
  readBytes,
  relativeWithin,
  walkFiles,
} from "./guard_support";
type Violation = {
  file: string;
  line: number;
  rule: string;
  message: string;
};

type ScanResult = {
  violations: Violation[];
  references: number;
  releaseLinks: number;
  srcCppCount: number;
};

const PATH_ROOTS = [
  "src", "tests", "cli", "cmake", "scripts", "assets", "devtools", "examples",
  "evidence", "skills", "third_party", "tools", "csharp_bridge", "unity",
  ".agents", ".handoff", ".github", "bin",
];

const HISTORICAL_REFERENCES: Array<{ path: string; reason: string }> = [
  { path: ".handoff/evidence/T-01/callpath-finding.md", reason: "历史证据页引用" },
  { path: ".handoff/evidence/T-02/mapping.md", reason: "历史证据页引用" },
  { path: ".handoff/evidence/T-03/verdict.md", reason: "历史证据页引用" },
  { path: ".handoff/evidence/T-04/mapping-12-16-17-39.md", reason: "历史证据页引用" },
  { path: ".handoff/evidence/T-08/manifest.md", reason: "历史证据页引用" },
  { path: ".handoff/library/HARNESS_LIBRARY.md", reason: "历史交接资产引用" },
  { path: "assets/HARNESS_LIBRARY.md", reason: "历史交接资产引用" },
  { path: "assets/fixed-task-brief.md", reason: "历史交接资产引用" },
  { path: "cli/src/commands/serve.ts", reason: "已删除的 serve 命令" },
  { path: "examples/INDEX.md", reason: "历史示例索引引用" },
  { path: "examples/e2e/jam.json", reason: "按需生成的示例产物" },
  { path: "scripts/cmake_ops.py", reason: "已删除的 Python 构建脚本" },
  { path: "scripts/test_package_integrity.py", reason: "已删除的 Python 脚本" },
  { path: "tests/config/26_user_tools_code_mode.json", reason: "已删除的 L2 用例配置" },
  { path: "tests/guard/main_thread_guard.py", reason: "已迁移到 TypeScript 的旧守卫" },
  { path: "tests/integration/mcp_test_client.cpp", reason: "已删除的 MCP 测试客户端" },
  { path: "tests/probe/mcp_transport_probe.cpp", reason: "已迁移的传输探针源路径" },
  { path: "tests/scripts/test_cli_contract.py", reason: "已删除的 Python CLI 契约脚本" },
  { path: "tests/unit/mcp_image_content_test.cpp", reason: "已删除的 MCP 图片单测" },
  { path: "tests/unit/skill_resources_test.cpp", reason: "已删除的技能资源单测" },
  { path: "tools/embed_skills.py", reason: "已删除的 Python 技能嵌入脚本" },
  { path: "tools/tool_decl.hpp", reason: "已迁移的工具声明头旧路径" },
  { path: "src/args.ts", reason: "cli.md 中以 cli/ 为根的简写路径" },
  { path: "src/commands/restart.ts", reason: "cli.md 中以 cli/ 为根的简写路径" },
  { path: "src/commands/start.ts", reason: "cli.md 中以 cli/ 为根的简写路径" },
  { path: "src/commands/stop-diagnosis.ts", reason: "cli.md 中以 cli/ 为根的简写路径" },
  { path: "src/commands/stop.ts", reason: "cli.md 中以 cli/ 为根的简写路径" },
  { path: "src/core/transport/mcp_http_shim.cpp", reason: "已删除的 HTTP 传输垫片" },
  { path: "src/errors.ts", reason: "cli.md 中以 cli/ 为根的简写路径" },
  { path: "src/ipc/client.ts", reason: "cli.md 中以 cli/ 为根的简写路径" },
  { path: "src/main.ts", reason: "cli.md 中以 cli/ 为根的简写路径" },
  { path: "src/output.ts", reason: "cli.md 中以 cli/ 为根的简写路径" },
  { path: "src/payload.ts", reason: "cli.md 中以 cli/ 为根的简写路径" },
  { path: "src/platform.ts", reason: "cli.md 中以 cli/ 为根的简写路径" },
  { path: "src/preflight.ts", reason: "cli.md 中以 cli/ 为根的简写路径" },
  { path: "src/probe.ts", reason: "cli.md 中以 cli/ 为根的简写路径" },
  { path: "src/process.ts", reason: "cli.md 中以 cli/ 为根的简写路径" },
  { path: "src/registry.ts", reason: "cli.md 中以 cli/ 为根的简写路径" },
  { path: "src/rpc/client.ts", reason: "cli.md 中以 cli/ 为根的简写路径" },
  { path: "src/target.ts", reason: "cli.md 中以 cli/ 为根的简写路径" },
  { path: "src/tools/base/authorization.hpp", reason: "已删除的授权门头文件" },
  { path: "src/util/mcp_image_content.hpp", reason: "已删除的 MCP 图片工具头" },
];

const HISTORICAL_SET = new Set(HISTORICAL_REFERENCES.map((entry) => entry.path));
const EXCLUDED_PREFIXES = [
  "docs/wiki/changelog/",
  "docs/wiki/release-notes/",
  "docs/wiki/evidence/",
];
const PATH_TOKEN = new RegExp(`^(?:${PATH_ROOTS.map(escapeRegExp).join("|")})/[A-Za-z0-9_.#/\\-]+$`);
const FILE_TOKEN = /\.[A-Za-z0-9]{1,6}$/;

function readUtf8(file: string): string {
  return decodeUtf8Strict(readBytes(file));
}

function candidatePaths(content: string): Array<{ token: string; line: number }> {
  const found: Array<{ token: string; line: number }> = [];
  const patterns = [
    /\[[^\]\n]*\]\(([^)\s]+)\)/g,
    /`([^`\n]+)`/g,
  ];
  for (const pattern of patterns) {
    let match: RegExpExecArray | null;
    while ((match = pattern.exec(content)) !== null) {
      const parts = match[1].split(/\s+/);
      for (const raw of parts) {
        const token = raw.replace(/^[\(\[]+/, "").replace(/[.,;:)\]]+$/, "").replace(/#.*$/, "");
        if (!PATH_TOKEN.test(token) || !FILE_TOKEN.test(token)) continue;
        if (token.includes("...") || token.includes("\\")) continue;
        const line = content.slice(0, match.index).split("\n").length;
        found.push({ token, line });
      }
    }
  }
  return found;
}

function checkReferences(root: string, violations: Violation[]): number {
  const directories = [path.join(root, "docs", "wiki"), path.join(root, ".agents", "skills")];
  let count = 0;
  const files: string[] = [];
  for (const dir of directories) {
    if (!fs.existsSync(dir) || !fs.statSync(dir).isDirectory()) continue;
    for (const file of walkFiles(dir)) {
      if (file.endsWith(".md")) files.push(file);
    }
  }
  try {
    for (const entry of fs.readdirSync(root, { withFileTypes: true })) {
      if (!entry.isFile()) continue;
      if (/^README.*\.md$/.test(entry.name) || entry.name === "INSTALL.md" || entry.name === "AGENTS.md") {
        files.push(path.join(root, entry.name));
      }
    }
  } catch {
    // 根目录不可读时仅跳过扩面文件，wiki/skills 扫描结果不变
  }
  for (const relative of ["tests/README.md", "tests/cli/README.md"]) {
    const file = path.join(root, ...relative.split("/"));
    if (fs.existsSync(file)) files.push(file);
  }
  for (const file of files) {
    const relative = path.relative(root, file).split(path.sep).join("/");
    if (EXCLUDED_PREFIXES.some((prefix) => relative.startsWith(prefix)) || relative === "docs/wiki/log.md") continue;
    const content = readUtf8(file);
    content.split("\n").forEach((text, index) => {
      if (FIXED_TOTAL.test(text.replace(/[*`]/g, ""))) {
        violations.push({ file: relative, line: index + 1, rule: "fixed-catalog-count", message: "请按组合行为说明能力，移除固定工具或动词总数" });
      }
      if (/\bgda\s+call\s+[^`]*?--process\b/.test(text)) {
        violations.push({ file: relative, line: index + 1, rule: "legacy-dispatch", message: "请改用原生组合调用" });
      }
    });
    for (const candidate of candidatePaths(content)) {
      count += 1;
      if (HISTORICAL_SET.has(candidate.token)) continue;
      if (candidate.token.startsWith("cli/")) continue;
      if (fs.existsSync(path.join(root, candidate.token))) continue;
      violations.push({
        file: relative,
        line: candidate.line,
        rule: "missing-path",
        message: `引用了不存在的仓库路径 ${candidate.token}`,
      });
    }
  }
  return count;
}

function checkReleaseNoteLinks(root: string, violations: Violation[]): number {
  const dir = path.join(root, "docs", "release-notes");
  if (!fs.existsSync(dir) || !fs.statSync(dir).isDirectory()) return 0;
  let count = 0;
  for (const file of walkFiles(dir)) {
    if (!file.endsWith(".md")) continue;
    const relative = path.relative(root, file).split(path.sep).join("/");
    const lines = readUtf8(file).split("\n");
    for (let index = 0; index < lines.length; index += 1) {
      for (const match of lines[index].matchAll(/\[[^\]\n]*\]\(([^)\s]+)\)/g)) {
        const target = match[1];
        if (/^(?:[a-z][a-z0-9+.-]*:|#)/i.test(target)) continue;
        count += 1;
        let clean = target.replace(/#.*$/, "");
        if (clean === "") continue;
        try {
          clean = decodeURIComponent(clean);
        } catch {}
        const resolved = path.resolve(path.dirname(file), clean);
        if (relativeWithin(root, resolved) === null) {
          violations.push({
            file: relative,
            line: index + 1,
            rule: "relative-link-outside-root",
            message: `相对链接越出仓库根目录 ${target}`,
          });
          continue;
        }
        if (!fs.existsSync(resolved)) {
          if (/\.agents\/skills\/[^/]+\/SKILL\.md$/.test(clean)) continue;
          violations.push({
            file: relative,
            line: index + 1,
            rule: "missing-relative-link",
            message: `相对链接目标不存在 ${target}`,
          });
        }
      }
    }
  }
  return count;
}

const CLI_PAGE = "docs/wiki/modules/cli.md";
const FIXED_TOTAL = /(?:目录总数|工具总数|工具数量|域工具|元工具|系统工具|域数|动词(?:总数|共)|catalog_total|domain_total|meta_total|system_total|domain_count)\s*[为共:=：]?\s*\d+|\d+\s*(?:个(?:域工具|元工具|系统工具|工具|动词)|(?:域工具|元工具|系统工具|工具|动词)(?=$|[\s，。、；）]))|\b\d+\s+(?:registered\s+)?tools\b/i;

function checkComposition(root: string, violations: Violation[]): void {
  const file = path.join(root, CLI_PAGE);
  if (!fs.existsSync(file)) {
    violations.push({ file: CLI_PAGE, line: 1, rule: "missing-composition-page", message: "缺少 CLI 组合行为说明" });
    return;
  }
  const content = readUtf8(file);
  const examples = content.split(/[\n`]/).map((part) => part.trim().replace(/\s+/g, " "));
  const requirements: Array<[string, RegExp]> = [
    ["根帮助", /^gda --help$/],
    ["发现帮助", /^gda discover --help$/],
    ["目录发现", /^gda discover --format json$/],
    ["实例登记", /^gda discover --instances$/],
    ["动作帮助", /^gda <action> --help$/],
    ["目录驱动调用与确认", /^gda <action> --backend NAME --instance ID --<dimension> TARGET --args JSON --confirm$/],
  ];
  for (const [label, pattern] of requirements) {
    if (!examples.some((example) => pattern.test(example))) {
      violations.push({ file: CLI_PAGE, line: 1, rule: "missing-composition-example", message: `缺少${label}示例` });
    }
  }
  if (!/回读|读回|read[- ]?back/i.test(content)) {
    violations.push({ file: CLI_PAGE, line: 1, rule: "missing-read-back", message: "说明如何在写入后回读验证" });
  }
  const blocks = [...content.matchAll(/```json\s*\n([\s\S]*?)\n```/g)];
  let program: { v?: unknown; steps?: unknown } | null = null;
  for (const block of blocks) {
    try {
      const parsed: unknown = JSON.parse(block[1] ?? "");
      if (parsed && typeof parsed === "object" && (parsed as { v?: unknown }).v === 1) {
        program = parsed as { v?: unknown; steps?: unknown };
        break;
      }
    } catch {
      // 无效的 JSON 示例与缺少合法程序示例同样报错
    }
  }
  const steps = Array.isArray(program?.steps)
    ? program.steps.filter((step): step is Record<string, unknown> => !!step && typeof step === "object")
    : [];
  const write = steps.findIndex((step) => step.confirm === true);
  const writeArgs = write >= 0 ? JSON.stringify(steps[write]?.args ?? {}) : "";
  const referenced = steps.slice(0, write < 0 ? 0 : write).some((step) =>
    typeof step.as === "string" && step.as.length > 0 && writeArgs.includes(`"$ref":"${step.as}"`));
  if (write < 0 || !referenced) {
    violations.push({ file: CLI_PAGE, line: 1, rule: "invalid-program-example", message: "用目录驱动 JSON 程序演示确认写入并引用前一步结果" });
  }
}

function checkIndex(root: string, violations: Violation[]): void {
  const wikiDir = path.join(root, "docs", "wiki");
  const indexFile = path.join(wikiDir, "index.md");
  if (!fs.existsSync(indexFile) || !fs.existsSync(wikiDir)) return;
  const content = readUtf8(indexFile);
  const linked = new Map<string, number>();
  for (const match of content.matchAll(/\[[^\]\n]*\]\(([^)\s]+)\)/g)) {
    let target = match[1].replace(/#.*$/, "");
    if (target === "" || /^(?:[a-z][a-z0-9+.-]*:)/i.test(target)) continue;
    if (!target.endsWith(".md")) continue;
    try {
      target = decodeURIComponent(target);
    } catch {
      // 保持原样参与集合比较
    }
    const resolved = path.normalize(path.join(wikiDir, target));
    const relative = path.relative(root, resolved).split(path.sep).join("/");
    if (!linked.has(relative)) linked.set(relative, lineAt(content, match.index));
  }
  const actual = new Set(
    walkFiles(wikiDir)
      .filter((file) => file.endsWith(".md"))
      .map((file) => path.relative(root, file).split(path.sep).join("/")),
  );
  for (const page of [...actual].sort()) {
    if (!linked.has(page)) {
      violations.push({ file: "docs/wiki/index.md", line: 1, rule: "index-drift", message: "页面未被 index 收录 " + page });
    }
  }
  for (const [target, line] of linked) {
    if (!actual.has(target)) {
      violations.push({ file: "docs/wiki/index.md", line, rule: "index-drift", message: "index 链接指向不存在页面 " + target });
    }
  }
}

function checkVersions(root: string, violations: Violation[]): void {
  const versionFile = path.join(root, "VERSION");
  if (!fs.existsSync(versionFile)) return;
  const expected = readUtf8(versionFile).trim();
  if (expected === "") return;
  const wikiDir = path.join(root, "docs", "wiki");
  if (!fs.existsSync(wikiDir)) return;
  const pattern = /(?<![0-9.])0\.\d+\.\d+(?:-[A-Za-z0-9]+)?(?![0-9.])/g;
  for (const file of walkFiles(wikiDir)) {
    if (!file.endsWith(".md")) continue;
    const relative = path.relative(root, file).split(path.sep).join("/");
    if (EXCLUDED_PREFIXES.some((prefix) => relative.startsWith(prefix)) || relative === "docs/wiki/log.md") continue;
    const lines = readUtf8(file).split("\n");
    for (let index = 0; index < lines.length; index += 1) {
      for (const match of lines[index].matchAll(pattern)) {
        if (match[0] !== expected) {
          violations.push({
            file: relative,
            line: index + 1,
            rule: "version-drift",
            message: "版本字面量 " + match[0] + " 与根 VERSION " + expected + " 不一致",
          });
        }
      }
    }
  }
}

function lineAt(content: string, index: number): number {
  return content.slice(0, index).split("\n").length;
}

function scan(root: string): ScanResult {
  const violations: Violation[] = [];
  const references = checkReferences(root, violations);
  const releaseLinks = checkReleaseNoteLinks(root, violations);
  checkComposition(root, violations);
  checkIndex(root, violations);
  checkVersions(root, violations);
  const srcCppCount = walkFiles(path.join(root, "src")).filter((file) => file.endsWith(".cpp")).length;
  return { violations, references, releaseLinks, srcCppCount };
}

function report(result: ScanResult): number {
  result.violations.sort((a, b) => `${a.file}:${a.line}:${a.rule}`.localeCompare(`${b.file}:${b.line}:${b.rule}`));
  for (const violation of result.violations) {
    process.stderr.write(`${violation.file}:${violation.line}: [${violation.rule}] ${violation.message}\n`);
  }
  if (result.violations.length > 0) {
    process.stderr.write(`wiki-guard FAILED with ${result.violations.length} violation(s)\n`);
    return 1;
  }
  process.stdout.write(`wiki-guard OK (${result.references} path references, ${result.releaseLinks} release-note links, src_cpp=${result.srcCppCount})\n`);
  return 0;
}
type Fixture = {
  wikiPages?: Record<string, string>;
  skills?: Record<string, string>;
  releaseNotes?: Record<string, string>;
  omitCli?: boolean;
  rootFiles?: Record<string, string>;
  version?: string;
};

function writeFixture(root: string, fixture: Fixture): void {
  const write = (relative: string, content: string): void => {
    const target = path.join(root, relative);
    fs.mkdirSync(path.dirname(target), { recursive: true });
    fs.writeFileSync(target, content, "utf8");
  };
  write("docs/wiki/tests.md", "# 测试体系");
  for (const [relative, content] of Object.entries(fixture.wikiPages ?? {})) write(`docs/wiki/${relative}`, content);
  for (const [relative, content] of Object.entries(fixture.skills ?? {})) write(`.agents/skills/${relative}`, content);
  for (const [relative, content] of Object.entries(fixture.releaseNotes ?? {})) write(`docs/release-notes/${relative}`, content);
  write("VERSION", (fixture.version ?? "0.4.3") + "\n");
  for (const [relative, content] of Object.entries(fixture.rootFiles ?? {})) write(relative, content);
  write("src/probe.cpp", "");
}

type Case = {
  name: string;
  fixture: Fixture;
  expected: string[];
};

function selfTest(): number {
  const tick = String.fromCharCode(96);
  const fence = String.fromCharCode(96).repeat(3);
  const examples = [
    "gda --help",
    "gda discover --help",
    "gda discover --format json",
    "gda discover --instances",
    "gda <action> --help",
    "gda <action> --backend NAME --instance ID --<dimension> TARGET --args JSON --confirm",
    "写入后回读。",
  ];
  const programExample = fence + "json\n" +
    '{"v":1,"backend":"godot","steps":[{"action":"<read_action>","as":"before"},' +
    '{"action":"<write_action>","args":{"value":{"$ref":"before"}},"confirm":true}]}' +
    "\n" + fence;
  const cliExamples = [...examples, programExample].join("\n") + "\n";
  const cases: Case[] = [
    { name: "clean without catalog", fixture: {}, expected: [] },
    ...examples.map((example, index) => ({
      name: `missing ${example}`,
      fixture: { wikiPages: { "modules/cli.md": cliExamples.replace(example + "\n", "") } },
      expected: [index === examples.length - 1 ? "missing-read-back" : "missing-composition-example"],
    })),
    ...["", programExample.replace('"$ref":"before"', '"value":"literal"'),
      programExample.replace('"v":1', '"v":2')].map((replacement) => ({
      name: `invalid program example ${replacement.slice(0, 24)}`,
      fixture: { wikiPages: { "modules/cli.md": cliExamples.replace(programExample, replacement) } },
      expected: ["invalid-program-example"],
    })),
    {
      name: "missing CLI page",
      fixture: { omitCli: true },
      expected: ["missing-composition-page"],
    },
    {
      name: "unconfirmed write",
      fixture: { wikiPages: { "modules/cli.md": cliExamples.replace(" --confirm", "") } },
      expected: ["missing-composition-example"],
    },
    {
      name: "fixed totals in current docs",
      fixture: { wikiPages: { "overview.md": "目录总数为 42" } },
      expected: ["fixed-catalog-count"],
    },
    {
      name: "fixed totals in readme",
      fixture: { rootFiles: { "README.md": "暴露 42 个工具" } },
      expected: ["fixed-catalog-count"],
    },
    {
      name: "historical totals and unrelated numbers",
      fixture: { wikiPages: { "log.md": "目录总数为 42", "tests.md": "运行 42 个测试" } },
      expected: [],
    },
    {
      name: "exit codes are not totals",
      fixture: { rootFiles: { "INSTALL.md": "`1` 工具失败，`2` 传输失败" } },
      expected: [],
    },
    {
      name: "legacy process dispatch",
      fixture: { rootFiles: { "README.md": "`gda call --process old_name`" } },
      expected: ["legacy-dispatch"],
    },
    {
      name: "wiki missing path",
      fixture: { wikiPages: { "page.md": `见 ${String.fromCharCode(96)}src/core/wiki_guard_absent_probe.cpp${String.fromCharCode(96)}` } },
      expected: ["missing-path"],
    },
    {
      name: "skill missing path",
      fixture: { skills: { "demo/SKILL.md": `见 ${String.fromCharCode(96)}tests/guard/wiki_guard_absent_probe.ts${String.fromCharCode(96)}` } },
      expected: ["missing-path"],
    },
    {
      name: "historical whitelist",
      fixture: { wikiPages: { "history.md": `旧路径 ${String.fromCharCode(96)}tests/probe/mcp_transport_probe.cpp${String.fromCharCode(96)}` } },
      expected: [],
    },
    {
      name: "excluded changelog page",
      fixture: { wikiPages: { "changelog/old.md": `旧路径 ${String.fromCharCode(96)}src/absent_old.cpp${String.fromCharCode(96)}` } },
      expected: [],
    },
    {
      name: "glob and placeholder ignored",
      fixture: { wikiPages: { "globs.md": `${String.fromCharCode(96)}src/*/missing.cpp${String.fromCharCode(96)} ${String.fromCharCode(96)}tests/<name>_test.cpp${String.fromCharCode(96)}` } },
      expected: [],
    },
    {
      name: "release note missing relative link",
      fixture: { releaseNotes: { "broken.md": "[x](../../missing/absent.cpp)" } },
      expected: ["missing-relative-link"],
    },
    {
      name: "release note valid relative link",
      fixture: { releaseNotes: { "ok.md": "[tests](../wiki/tests.md)" } },
      expected: [],
    },
    {
      name: "release note percent-encoded relative link",
      fixture: { releaseNotes: { "ok.md": "[page](../wiki/my%20page.md)" }, wikiPages: { "my page.md": "# 页面" } },
      expected: [],
    },
    {
      name: "release note out-of-tree relative link",
      fixture: { releaseNotes: { "escape.md": "[x](../../../../etc/passwd)" } },
      expected: ["relative-link-outside-root"],
    },
    {
      name: "root readme missing path",
      fixture: { rootFiles: { "README.md": "见 " + tick + "src/wiki_guard_absent_probe.cpp" + tick } },
      expected: ["missing-path"],
    },
    {
      name: "root readme cli prefix exempt",
      fixture: { rootFiles: { "README.md": "见 " + tick + "cli/src/wiki_guard_absent.ts" + tick } },
      expected: [],
    },
    {
      name: "index aligned",
      fixture: { wikiPages: { "index.md": "# 导航\n\n| 页面 |\n| --- |\n| [index.md](index.md) |\n| [tests.md](tests.md) |\n| [cli](modules/cli.md) |\n" } },
      expected: [],
    },
    {
      name: "index missing page",
      fixture: { wikiPages: { "index.md": "# 导航\n\n| 页面 |\n| --- |\n| [tests.md](tests.md) |\n| [cli](modules/cli.md) |\n" } },
      expected: ["index-drift"],
    },
    {
      name: "version literal mismatch",
      fixture: { wikiPages: { "page.md": "版本 " + tick + "0.9.9" + tick + " 示例" } },
      expected: ["version-drift"],
    },
    {
      name: "ip literal is not version",
      fixture: { wikiPages: { "page.md": "绑定 " + tick + "127.0.0.1" + tick + " 回环" } },
      expected: [],
    },
  ];
  for (const testCase of cases) {
    const root = fs.mkdtempSync(path.join(os.tmpdir(), "gda-wiki-guard-"));
    try {
      const fixture = testCase.fixture;
      writeFixture(root, {
        ...fixture,
        wikiPages: fixture.omitCli ? fixture.wikiPages : { "modules/cli.md": cliExamples, ...fixture.wikiPages },
      });
      const result = scan(root);
      const actual = [...new Set(result.violations.map((violation) => violation.rule))].sort();
      const expected = [...testCase.expected].sort();
      if (JSON.stringify(actual) !== JSON.stringify(expected)) {
        process.stderr.write(`wiki-guard self-test FAIL ${testCase.name}: ${JSON.stringify(actual)} != ${JSON.stringify(expected)}\n`);
        return 1;
      }
      process.stdout.write(`wiki-guard self-test OK: ${testCase.name}\n`);
    } finally {
      fs.rmSync(root, { recursive: true, force: true });
    }
  }
  process.stdout.write("wiki-guard self-test OK\n");
  return 0;
}

function main(): number {
  const args = process.argv.slice(2);
  if (args.length === 1 && args[0] === "--self-test") return selfTest();
  let root = ROOT;
  if (args.length === 2 && args[0] === "--root") {
    root = path.resolve(args[1]);
  } else if (args.length > 0) {
    process.stderr.write("usage: wiki_guard.ts [--root <dir>] [--self-test]\n");
    return 2;
  }
  if (!fs.existsSync(root) || !fs.statSync(root).isDirectory()) {
    process.stderr.write(`wiki-guard: root is not a directory: ${root}\n`);
    return 2;
  }
  try {
    return report(scan(root));
  } catch (error) {
    process.stderr.write(`wiki-guard: read error: ${error instanceof Error ? error.message : String(error)}\n`);
    return 2;
  }
}

process.exitCode = main();