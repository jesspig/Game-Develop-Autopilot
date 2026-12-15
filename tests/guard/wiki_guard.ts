import fs from "node:fs";
import os from "node:os";
import path from "node:path";

import {
  ROOT,
  decodeUtf8Strict,
  escapeRegExp,
  readBytes,
  relOf,
  walkFiles,
} from "./guard_support";
import { renderToolPageBody, type ToolPageBaseline } from "./tool_pages_render";

type Violation = {
  file: string;
  line: number;
  rule: string;
  message: string;
};

type Baseline = {
  aliasCount: number;
  catalogTotal: number;
  metaTotal: number;
  catalogRowCount: number;
  matrixRowCount: number;
  rowsLength: number;
};

type ScanResult = {
  violations: Violation[];
  references: number;
  releaseLinks: number;
  baseline: Baseline;
  srcCppCount: number;
};

const PATH_ROOTS = [
  "src", "tests", "cli", "cmake", "scripts", "assets", "devtools", "examples",
  "evidence", "skills", "third_party", "tools", "csharp_bridge",
  ".agents", ".handoff", ".github", "bin",
];

const EXPECTED = {
  aliasCount: 317,
  catalogRowCount: 568,
  matrixRowCount: 564,
  srcCppCount: 171,
  catalogTotal: 253,
  metaTotal: 3,
  domainTotal: 249,
  systemTotal: 1,
  domainCount: 37,
  catalogTarget: 280,
  targetRangeMin: 252,
  targetRangeMax: 308,
  strictRedundant: 32,
  schemaNonEmpty: 236,
  schemaEmpty: 17,
  testTotal: 2221,
  testCombo: 1232,
} as const;
const TEST_LAYER_ORDER = ["guard", "unit", "boundary", "integration", "cli_unit", "cli_contract", "gcp_contract"] as const;
const EXPECTED_TEST_LAYERS: Record<string, number> = {
  guard: 40,
  unit: 845,
  boundary: 387,
  integration: 765,
  cli_unit: 155,
  cli_contract: 9,
  gcp_contract: 20,
};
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

function readJson(file: string): Record<string, unknown> {
  const parsed: unknown = JSON.parse(readUtf8(file));
  if (parsed === null || typeof parsed !== "object" || Array.isArray(parsed)) {
    throw new Error(`${relOf(file)} must contain a JSON object`);
  }
  return parsed as Record<string, unknown>;
}

function numberField(record: Record<string, unknown>, key: string, file: string): number {
  const value = record[key];
  if (typeof value !== "number" || !Number.isInteger(value) || value < 0) {
    throw new Error(`${relOf(file)}: ${key} must be a non-negative integer`);
  }
  return value;
}

function collectBaseline(root: string): Baseline {
  const catalogFile = path.join(root, "tests", "data", "tool_catalog_baseline.json");
  const matrixFile = path.join(root, "tests", "data", "capability_matrix.json");
  const catalog = readJson(catalogFile);
  const matrix = readJson(matrixFile);
  const rows = matrix.rows;
  return {
    aliasCount: numberField(catalog, "alias_count", catalogFile),
    catalogTotal: numberField(catalog, "catalog_total", catalogFile),
    metaTotal: numberField(catalog, "meta_total", catalogFile),
    catalogRowCount: numberField(matrix, "catalog_row_count", matrixFile),
    matrixRowCount: numberField(matrix, "row_count", matrixFile),
    rowsLength: Array.isArray(rows) ? rows.length : -1,
  };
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
        const clean = target.replace(/#.*$/, "");
        if (clean === "") continue;
        if (!fs.existsSync(path.resolve(path.dirname(file), clean))) {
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

type ToolRecord = { name: string; domain: string; side_effect: string };
type ToolPageRow = { domain: string; declared: number; tools: Array<{ name: string; effect?: string; aliases: string[] }> };

function parseToolPage(text: string): { rows: ToolPageRow[]; headingTotal?: { domains: number; tools: number } } {
  const lines = text.split("\n");
  const rows: ToolPageRow[] = [];
  let current: ToolPageRow | null = null;
  let cols: string[] | null = null;
  let headingTotal: { domains: number; tools: number } | undefined;
  for (const line of lines) {
    if (headingTotal === undefined && /^# /.test(line)) {
      const match = line.match(/(\d+) 域 (\d+) 工具/);
      if (match !== null) headingTotal = { domains: Number(match[1]), tools: Number(match[2]) };
      continue;
    }
    const heading = line.match(/^## (.+?)（(\d+)[^）]*）\s*$/);
    if (heading !== null) {
      current = { domain: heading[1].trim(), declared: Number(heading[2]), tools: [] };
      rows.push(current);
      cols = null;
      continue;
    }
    if (/^## /.test(line)) {
      current = null;
      cols = null;
      continue;
    }
    if (current === null) continue;
    if (/^\|\s*工具\s*\|/.test(line)) {
      cols = line.split("|").map((cell) => cell.trim());
      continue;
    }
    if (cols === null || !/^\|/.test(line) || /^\|\s*[-: ]+\|/.test(line)) continue;
    const cells = line.split("|").map((cell) => cell.trim());
    const toolCell = cells[cols.indexOf("工具")] ?? "";
    const names = [...toolCell.matchAll(/`([a-z0-9_]+)`/g)].map((match) => match[1]);
    if (names.length === 0) continue;
    const effectIndex = cols.indexOf("副作用");
    const effectCell = effectIndex >= 0 ? (cells[effectIndex] ?? "").trim() : "";
    const parts = effectCell.split("/").map((part) => part.trim()).filter((part) => part !== "");
    const aliasIndex = cols.findIndex((cell) => cell.includes("旧名") || cell.includes("别名"));
    const aliasCell = aliasIndex > 0 ? (cells[aliasIndex] ?? "") : "";
    const aliases = [...aliasCell.matchAll(/`([a-z0-9_]+)`/g)].map((match) => match[1]);
    names.forEach((name, index) => {
      const effect = effectIndex < 0 ? undefined : parts.length === names.length ? parts[index] : parts.length === 1 ? parts[0] : undefined;
      current!.tools.push({ name, effect, aliases });
    });
  }
  return { rows, headingTotal };
}

function toolPageBodyLines(text: string): { lines: string[]; startLine: number } {
  const normalized = text.replace(/\r\n/g, "\n").replace(/\r/g, "\n");
  const all = normalized.split("\n");
  let startIndex = 0;
  let startLine = 1;
  if (all[0]?.trim() === "---") {
    const closeIndex = all.findIndex((line, index) => index > 0 && line.trim() === "---");
    if (closeIndex >= 0) {
      startIndex = closeIndex + 1;
      startLine = closeIndex + 2;
    }
  }
  let lines = all.slice(startIndex);
  if (lines[0] === "") {
    lines = lines.slice(1);
    startLine += 1;
  }
  if (lines.length > 0 && lines[lines.length - 1] === "") lines = lines.slice(0, -1);
  return { lines, startLine };
}

function checkToolPages(root: string, violations: Violation[]): void {
  const baselineFile = path.join(root, "tests", "data", "tool_catalog_baseline.json");
  const matrixFile = path.join(root, "tests", "data", "capability_matrix.json");
  if (!fs.existsSync(baselineFile) || !fs.existsSync(matrixFile)) return;
  const baseline = readJson(baselineFile);
  const toolList = baseline.tools;
  const rawByDomain = baseline.by_domain;
  if (!Array.isArray(toolList) || rawByDomain === null || typeof rawByDomain !== "object") return;
  const tools = toolList as ToolRecord[];
  const byDomain = rawByDomain as Record<string, number>;
  const aliasMappings = Array.isArray(baseline.alias_mappings) ? (baseline.alias_mappings as Array<{ name: string; canonical: string }>) : [];
  const aliasToCanon = new Map(aliasMappings.map((mapping) => [mapping.name, mapping.canonical]));
  const baselineNames = new Set(tools.map((tool) => tool.name));
  const domainTotal = typeof baseline.domain_total === "number" ? baseline.domain_total : tools.length;
  const expectedDomains = Object.keys(byDomain).sort();
  for (const page of ["docs/wiki/modules/tools_ops_a.md", "docs/wiki/modules/tools_ops_b.md"]) {
    const file = path.join(root, page);
    if (!fs.existsSync(file)) continue;
    const parsed = parseToolPage(readUtf8(file));
    const covered: string[] = [];
    let listedTotal = 0;
    const declaredTotal = parsed.rows.reduce((sum, row) => sum + row.declared, 0);
    for (const row of parsed.rows) {
      covered.push(row.domain);
      const expected = byDomain[row.domain];
      if (expected === undefined) {
        violations.push({ file: page, line: 1, rule: "tool-page-drift", message: `未知域 ${row.domain}（不在基线 by_domain 内）` });
        continue;
      }
      if (row.declared !== expected) {
        violations.push({ file: page, line: 1, rule: "tool-page-drift", message: `${row.domain}: 标题声明 ${row.declared}，基线 ${expected}` });
      }
      const expectedTools = new Map(tools.filter((tool) => tool.domain === row.domain).map((tool) => [tool.name, tool]));
      const listed = new Set(row.tools.map((tool) => tool.name));
      listedTotal += listed.size;
      for (const name of expectedTools.keys()) {
        if (!listed.has(name)) violations.push({ file: page, line: 1, rule: "tool-page-drift", message: `${row.domain}: 漏列 ${name}` });
      }
      for (const entry of row.tools) {
        const tool = expectedTools.get(entry.name);
        if (tool === undefined) {
          violations.push({ file: page, line: 1, rule: "tool-page-drift", message: `${row.domain}: 基线无此工具 ${entry.name}` });
          continue;
        }
        if (entry.effect !== undefined && entry.effect !== tool.side_effect) {
          violations.push({ file: page, line: 1, rule: "tool-page-drift", message: `${entry.name}: 表内副作用[${entry.effect}]，基线 ${tool.side_effect}` });
        }
        for (const alias of entry.aliases) {
          const canonical = aliasToCanon.get(alias);
          if (canonical === undefined) {
            violations.push({ file: page, line: 1, rule: "tool-page-drift", message: `${entry.name}: 别名 ${alias} 不在基线 alias_mappings` });
          } else if (baselineNames.has(canonical) && canonical !== entry.name) {
            violations.push({ file: page, line: 1, rule: "tool-page-drift", message: `${entry.name}: 别名 ${alias} 实指 ${canonical}` });
          }
        }
      }
    }
    if (parsed.headingTotal !== undefined) {
      if (parsed.headingTotal.domains !== covered.length || parsed.headingTotal.tools !== listedTotal) {
        violations.push({ file: page, line: 1, rule: "tool-page-drift", message: `标题合计 ${parsed.headingTotal.domains} 域 ${parsed.headingTotal.tools} 工具，表内 ${covered.length} 域 ${listedTotal} 工具` });
      }
    }
    if (declaredTotal !== listedTotal) {
      violations.push({ file: page, line: 1, rule: "tool-page-drift", message: `分节声明合计 ${declaredTotal}，表内实际 ${listedTotal}` });
    }
    const duplicated = covered.filter((domain, index) => covered.indexOf(domain) !== index);
    if (duplicated.length > 0) violations.push({ file: page, line: 1, rule: "tool-page-drift", message: `重复域 ${[...new Set(duplicated)].join(",")}` });
  }
  const allPages = ["docs/wiki/modules/tools_ops_a.md", "docs/wiki/modules/tools_ops_b.md"]
    .map((page) => path.join(root, page))
    .filter((file) => fs.existsSync(file));
  if (allPages.length === 2) {
    const covered: string[] = [];
    for (const file of allPages) {
      for (const row of parseToolPage(readUtf8(file)).rows) covered.push(row.domain);
    }
    const missing = expectedDomains.filter((domain) => !covered.includes(domain));
    if (missing.length > 0) violations.push({ file: "docs/wiki/modules", line: 1, rule: "tool-page-drift", message: `A/B 两组未覆盖域 ${missing.join(",")}` });
    const listed = new Set(covered);
    const extra = covered.filter((domain) => byDomain[domain] === undefined);
    if (extra.length > 0) violations.push({ file: "docs/wiki/modules", line: 1, rule: "tool-page-drift", message: `不在基线的域 ${[...new Set(extra)].join(",")}` });
    if (listed.size !== expectedDomains.length || covered.length !== expectedDomains.length) {
      violations.push({ file: "docs/wiki/modules", line: 1, rule: "tool-page-drift", message: `域覆盖数 ${covered.length}（去重 ${listed.size}），基线 ${expectedDomains.length}（域工具 ${domainTotal}）` });
    }
  }
  const renderBaseline = baseline as unknown as ToolPageBaseline;
  const regenPages = [
    { group: "A" as const, page: "docs/wiki/modules/tools_ops_a.md" },
    { group: "B" as const, page: "docs/wiki/modules/tools_ops_b.md" },
  ];
  for (const { group, page } of regenPages) {
    const file = path.join(root, page);
    if (!fs.existsSync(file)) continue;
    const expectedLines = renderToolPageBody(renderBaseline, group).replace(/\r\n/g, "\n").replace(/\r/g, "\n").split("\n");
    if (expectedLines.length > 0 && expectedLines[expectedLines.length - 1] === "") expectedLines.pop();
    const actual = toolPageBodyLines(readUtf8(file));
    const maxLength = Math.max(expectedLines.length, actual.lines.length);
    for (let index = 0; index < maxLength; index += 1) {
      if (actual.lines[index] !== expectedLines[index]) {
        violations.push({ file: page, line: actual.startLine + index, rule: "tool-page-not-generated", message: "正文与基线重生成结果不一致（首个不同行），请运行 bun devtools/render-tools-pages.ts 重生成" });
        break;
      }
    }
  }
}

function checkToolSurfaceNumbers(root: string, violations: Violation[]): void {
  const catalogFile = path.join(root, "tests", "data", "tool_catalog_baseline.json");
  if (!fs.existsSync(catalogFile)) return;
  const overviewFile = path.join(root, "docs", "wiki", "overview.md");
  const baselinePageFile = path.join(root, "docs", "wiki", "tool_surface_baseline.md");
  const conventionsFile = path.join(root, "docs", "wiki", "tool_surface_conventions.md");
  const baseDesignFile = path.join(root, "docs", "wiki", "tool_base_design.md");
  const buildFile = path.join(root, "docs", "wiki", "build.md");
  const hasOverview = fs.existsSync(overviewFile);
  const hasBaselinePage = fs.existsSync(baselinePageFile);
  const hasConventions = fs.existsSync(conventionsFile);
  const hasBaseDesign = fs.existsSync(baseDesignFile);
  const hasBuild = fs.existsSync(buildFile);
  const hasSurfaceDoc = hasOverview || hasBaselinePage || hasConventions || hasBaseDesign;
  if (!hasSurfaceDoc && !hasBuild) return;
  const catalogRel = "tests/data/tool_catalog_baseline.json";
  const catalog = readJson(catalogFile);
  const catTotal = numberField(catalog, "catalog_total", catalogFile);
  const domTotal = numberField(catalog, "domain_total", catalogFile);
  const metaTotal = numberField(catalog, "meta_total", catalogFile);
  const sysTotal = numberField(catalog, "system_total", catalogFile);
  const domCount = numberField(catalog, "domain_count", catalogFile);
  const schemaNonEmpty = numberField(catalog, "schema_non_empty", catalogFile);
  const schemaEmpty = numberField(catalog, "schema_empty", catalogFile);
  const strictRedundant = numberField(catalog, "strict_redundant_count", catalogFile);
  const targetFile = path.join(root, "tests", "data", "tool_surface_target.json");
  const target = fs.existsSync(targetFile) ? readJson(targetFile) : null;
  let targetCurrent = -1;
  let targetValue = -1;
  let targetExpected = -1;
  let targetStrict = -1;
  let targetRangeMin = -1;
  let targetRangeMax = -1;
  if (target !== null) {
    targetCurrent = numberField(target, "catalog_current", targetFile);
    targetValue = numberField(target, "catalog_target", targetFile);
    targetExpected = numberField(target, "catalog_expected", targetFile);
    targetStrict = numberField(target, "strict_prune_count", targetFile);
    const range = target.catalog_target_range;
    if (Array.isArray(range) && range.length === 2 && range.every((value) => typeof value === "number")) {
      targetRangeMin = range[0] as number;
      targetRangeMax = range[1] as number;
    } else {
      violations.push({ file: "tests/data/tool_surface_target.json", line: 1, rule: "numeric-drift", message: "catalog_target_range 不是二元数值数组" });
    }
  }
  const matrixFile = path.join(root, "tests", "data", "capability_matrix.json");
  let matrixRows = -1;
  let matrixCatalogRows = -1;
  if (fs.existsSync(matrixFile)) {
    const matrix = readJson(matrixFile);
    matrixRows = numberField(matrix, "row_count", matrixFile);
    matrixCatalogRows = numberField(matrix, "catalog_row_count", matrixFile);
  }
  if (hasSurfaceDoc) {
    const pins: Array<[string, number, number]> = [
      ["catalog_total", catTotal, EXPECTED.catalogTotal],
      ["domain_total", domTotal, EXPECTED.domainTotal],
      ["meta_total", metaTotal, EXPECTED.metaTotal],
      ["system_total", sysTotal, EXPECTED.systemTotal],
      ["domain_count", domCount, EXPECTED.domainCount],
      ["schema_non_empty", schemaNonEmpty, EXPECTED.schemaNonEmpty],
      ["schema_empty", schemaEmpty, EXPECTED.schemaEmpty],
      ["strict_redundant_count", strictRedundant, EXPECTED.strictRedundant],
    ];
    for (const [key, actual, expected] of pins) {
      if (actual !== expected) violations.push({ file: catalogRel, line: 1, rule: "numeric-drift", message: "基线字段 " + key + "=" + actual + "，期望=" + expected });
    }
    if (target !== null && (targetCurrent !== EXPECTED.catalogTotal || targetValue !== EXPECTED.catalogTarget || targetExpected !== EXPECTED.catalogTarget || targetRangeMin !== EXPECTED.targetRangeMin || targetRangeMax !== EXPECTED.targetRangeMax || targetStrict !== EXPECTED.strictRedundant)) {
      violations.push({ file: "tests/data/tool_surface_target.json", line: 1, rule: "numeric-drift", message: "目标面数值漂移：current=" + targetCurrent + ", target=" + targetValue + ", expected=" + targetExpected + ", range=" + targetRangeMin + "-" + targetRangeMax + ", strict=" + targetStrict });
    }
    if (matrixRows >= 0 && (matrixRows !== EXPECTED.matrixRowCount || matrixCatalogRows !== EXPECTED.catalogRowCount)) {
      violations.push({ file: "tests/data/capability_matrix.json", line: 1, rule: "numeric-drift", message: "矩阵行数漂移：row_count=" + matrixRows + ", catalog_row_count=" + matrixCatalogRows });
    }
  }
  if (hasOverview) {
    const content = readUtf8(overviewFile);
    const file = "docs/wiki/overview.md";
    checkDocNumber(content, /目录总数为\s*(\d+)/, 1, "目录总数", [EXPECTED.catalogTotal, catTotal], file, violations);
    checkDocNumber(content, /其中域工具\s*(\d+)/, 1, "域工具", [EXPECTED.domainTotal, domTotal], file, violations);
    checkDocNumber(content, /元工具\s*(\d+)/, 1, "元工具", [EXPECTED.metaTotal, metaTotal], file, violations);
    checkDocNumber(content, /系统工具\s*(\d+)/, 1, "系统工具", [EXPECTED.systemTotal, sysTotal], file, violations);
    checkDocNumber(content, /域数为\s*(\d+)/, 1, "域数", [EXPECTED.domainCount, domCount], file, violations);
  }
  if (hasBaselinePage) {
    const content = readUtf8(baselinePageFile);
    const file = "docs/wiki/tool_surface_baseline.md";
    const totalMatch = /目录总数\s*(\d+)\s*等于域工具\s*(\d+)\s*加元工具\s*(\d+)\s*加系统工具\s*(\d+)/.exec(content);
    if (totalMatch === null) {
      violations.push({ file, line: 1, rule: "numeric-drift", message: "「总数构成」缺少可核对的数字" });
    } else {
      const line = lineAt(content, totalMatch.index);
      expectCaptured(Number(totalMatch[1]), [EXPECTED.catalogTotal, catTotal], "目录总数", file, line, violations);
      expectCaptured(Number(totalMatch[2]), [EXPECTED.domainTotal, domTotal], "域工具", file, line, violations);
      expectCaptured(Number(totalMatch[3]), [EXPECTED.metaTotal, metaTotal], "元工具", file, line, violations);
      expectCaptured(Number(totalMatch[4]), [EXPECTED.systemTotal, sysTotal], "系统工具", file, line, violations);
    }
    checkDocNumber(content, /(\d+)\s*个域的工具数之和等于\s*(\d+)/, 1, "域数", [EXPECTED.domainCount, domCount], file, violations);
    checkDocNumber(content, /(\d+)\s*个域的工具数之和等于\s*(\d+)/, 2, "域工具合计", [EXPECTED.domainTotal, domTotal], file, violations);
    checkDocNumber(content, /`catalog_current`\s*为\s*(\d+)/, 1, "catalog_current", [EXPECTED.catalogTotal, catTotal, ...(target !== null ? [targetCurrent] : [])], file, violations);
    checkDocNumber(content, /均为\s*(\d+)/, 1, "catalog_target", [EXPECTED.catalogTarget, ...(target !== null ? [targetValue, targetExpected] : [])], file, violations);
    checkDocNumber(content, /目标区间为\s*(\d+)\s*(?:到|–|—|-)\s*(\d+)/, 1, "目标区间下限", [EXPECTED.targetRangeMin, ...(targetRangeMin >= 0 ? [targetRangeMin] : [])], file, violations);
    checkDocNumber(content, /目标区间为\s*(\d+)\s*(?:到|–|—|-)\s*(\d+)/, 2, "目标区间上限", [EXPECTED.targetRangeMax, ...(targetRangeMax >= 0 ? [targetRangeMax] : [])], file, violations);
    checkDocNumber(content, /行数\s*(\d+)/, 1, "矩阵行数", [EXPECTED.matrixRowCount, ...(matrixRows >= 0 ? [matrixRows] : [])], file, violations);
    checkDocNumber(content, /目录行\s*(\d+)/, 1, "目录行", [EXPECTED.catalogRowCount, ...(matrixCatalogRows >= 0 ? [matrixCatalogRows] : [])], file, violations);
    checkDocNumber(content, /严格冗余\s*(\d+)/, 1, "严格冗余", [EXPECTED.strictRedundant, strictRedundant, ...(target !== null ? [targetStrict] : [])], file, violations);
  }
  if (hasConventions) {
    const content = readUtf8(conventionsFile);
    const file = "docs/wiki/tool_surface_conventions.md";
    const bySide: Record<string, number> = {};
    let bySideOk = true;
    const bySideRaw: unknown = catalog.by_side_effect;
    if (bySideRaw === null || typeof bySideRaw !== "object" || Array.isArray(bySideRaw)) {
      bySideOk = false;
    } else {
      for (const [key, value] of Object.entries(bySideRaw as Record<string, unknown>)) {
        if (typeof value !== "number" || !Number.isInteger(value) || value < 0) {
          bySideOk = false;
          break;
        }
        bySide[key] = value;
      }
    }
    if (!bySideOk) violations.push({ file: catalogRel, line: 1, rule: "numeric-drift", message: "by_side_effect 不是非负整数计数对象" });
    const rows = new Map<string, { value: number; line: number }>();
    const allLines = content.split("\n");
    for (let index = 0; index < allLines.length; index += 1) {
      const rowMatch = allLines[index].match(/^\|\s*`([A-Za-z]+)`\s*\|\s*(\d+)\s*\|/);
      if (rowMatch === null) continue;
      if (rows.has(rowMatch[1])) {
        violations.push({ file, line: index + 1, rule: "numeric-drift", message: "副作用表重复类别 " + rowMatch[1] });
      } else {
        rows.set(rowMatch[1], { value: Number(rowMatch[2]), line: index + 1 });
      }
    }
    const sideSum = bySideOk ? Object.values(bySide).reduce((sum, value) => sum + value, 0) : -1;
    if (bySideOk) {
      for (const [key, expected] of Object.entries(bySide)) {
        const row = rows.get(key);
        if (row === undefined) {
          violations.push({ file, line: 1, rule: "numeric-drift", message: "副作用表缺少类别 " + key });
        } else {
          expectCaptured(row.value, [expected], "副作用 " + key, file, row.line, violations);
        }
      }
      for (const [key, row] of rows) {
        if (!(key in bySide)) violations.push({ file, line: row.line, rule: "numeric-drift", message: "副作用表多出类别 " + key });
      }
      const rowSum = [...rows.values()].reduce((sum, row) => sum + row.value, 0);
      const sumLineIndex = allLines.findIndex((line) => line.includes("合计"));
      expectCaptured(rowSum, [sideSum, catTotal], "副作用表合计", file, sumLineIndex >= 0 ? sumLineIndex + 1 : 1, violations);
    }
    checkDocNumber(content, /副作用分布共\s*(\d+)\s*类，合计\s*(\d+)/, 1, "副作用类别数", bySideOk ? [Object.keys(bySide).length] : [], file, violations);
    checkDocNumber(content, /副作用分布共\s*(\d+)\s*类，合计\s*(\d+)/, 2, "副作用合计", bySideOk ? [sideSum, catTotal] : [], file, violations);
    if (content.includes("仅域工具口径下")) {
      const domRaw: unknown = catalog.domain_by_side_effect;
      let domNone = -1;
      let domCode = -1;
      if (domRaw !== null && typeof domRaw === "object" && !Array.isArray(domRaw)) {
        const domRecord = domRaw as Record<string, unknown>;
        if (typeof domRecord.None === "number") domNone = domRecord.None;
        if (typeof domRecord.CodeExecute === "number") domCode = domRecord.CodeExecute;
      }
      if (domNone < 0 || domCode < 0) {
        violations.push({ file: catalogRel, line: 1, rule: "numeric-drift", message: "domain_by_side_effect 缺少 None/CodeExecute 计数" });
      } else {
        checkDocNumber(content, /`None`\s*为\s*(\d+)\s*且\s*`CodeExecute`\s*为\s*(\d+)/, 1, "域口径 None", [domNone], file, violations);
        checkDocNumber(content, /`None`\s*为\s*(\d+)\s*且\s*`CodeExecute`\s*为\s*(\d+)/, 2, "域口径 CodeExecute", [domCode], file, violations);
      }
    }
  }
  if (hasBaseDesign) {
    const content = readUtf8(baseDesignFile);
    const file = "docs/wiki/tool_base_design.md";
    checkDocNumber(content, /有模式\s*(\d+)\s*个、无模式\s*(\d+)\s*个/, 1, "有模式工具", [EXPECTED.schemaNonEmpty, schemaNonEmpty], file, violations);
    checkDocNumber(content, /有模式\s*(\d+)\s*个、无模式\s*(\d+)\s*个/, 2, "无模式工具", [EXPECTED.schemaEmpty, schemaEmpty], file, violations);
  }
  if (hasBuild) {
    const content = readUtf8(buildFile);
    const srcDir = path.join(root, "src");
    const disk = fs.existsSync(srcDir) ? walkFiles(srcDir).filter((entry) => entry.endsWith(".cpp")).length : -1;
    checkDocNumber(content, /\.cpp`\s*文件数为\s*(\d+)/, 1, "cpp 文件数", [EXPECTED.srcCppCount, ...(disk >= 0 ? [disk] : [])], "docs/wiki/build.md", violations);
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

function expectCaptured(value: number, expected: number[], label: string, file: string, line: number, violations: Violation[]): void {
  if (!expected.every((candidate) => candidate === value)) {
    violations.push({ file, line, rule: "numeric-drift", message: '「' + label + '」=' + value + '，期望=' + expected.join("/") });
  }
}

function checkDocNumber(content: string, pattern: RegExp, groupIndex: number, label: string, expected: number[], file: string, violations: Violation[]): void {
  const match = pattern.exec(content);
  if (match === null) {
    violations.push({ file, line: 1, rule: "numeric-drift", message: '「' + label + '」缺少可核对的数字' });
    return;
  }
  expectCaptured(Number(match[groupIndex]), expected, label, file, lineAt(content, match.index), violations);
}

function tableRows(content: string): Array<{ label: string; value: string; line: number }> {
  const rows: Array<{ label: string; value: string; line: number }> = [];
  const lines = content.split("\n");
  const start = lines.findIndex((line) => /^\|\s*条目\s*\|\s*当前数值/.test(line));
  if (start < 0) return rows;
  for (let i = start; i < lines.length; i += 1) {
    const line = lines[i];
    if (i > start && /^##\s/.test(line)) break;
    if (!/^\s*\|/.test(line)) continue;
    const cells = line.split("|").map((cell) => cell.trim());
    if (cells.length < 4) continue;
    rows.push({ label: cells[1], value: cells[2], line: i + 1 });
  }
  return rows;
}

function expectNumber(value: string, pattern: RegExp, label: string, expected: number, actual: number, file: string, line: number, violations: Violation[]): void {
  const match = pattern.exec(value);
  if (match === null) {
    violations.push({ file, line, rule: "numeric-drift", message: `数值核算总表「${label}」缺少可核对的数字` });
    return;
  }
  const documentValue = Number(match[1]);
  if (documentValue !== expected || documentValue !== actual) {
    violations.push({
      file,
      line,
      rule: "numeric-drift",
      message: `数值核算总表「${label}」=${documentValue}，基线/磁盘=${actual}，期望=${expected}`,
    });
  }
}

type TestInventory = { total: number; layers: Record<string, number>; combo: number };

function collectInventory(root: string): TestInventory | null {
  const file = path.join(root, "tests", "data", "test_inventory_baseline.json");
  if (!fs.existsSync(file)) return null;
  const inventory = readJson(file);
  const total = numberField(inventory, "total", file);
  const rawLayers: unknown = inventory.layers;
  if (rawLayers === null || typeof rawLayers !== "object" || Array.isArray(rawLayers)) {
    throw new Error("tests/data/test_inventory_baseline.json: layers must be an object");
  }
  const layers: Record<string, number> = {};
  for (const key of TEST_LAYER_ORDER) layers[key] = numberField(rawLayers as Record<string, unknown>, key, file);
  const rawGroups: unknown = inventory.groups;
  if (rawGroups === null || typeof rawGroups !== "object" || Array.isArray(rawGroups)) {
    throw new Error("tests/data/test_inventory_baseline.json: groups must be an object");
  }
  const combo = numberField(rawGroups as Record<string, unknown>, "unit|boundary", file);
  return { total, layers, combo };
}

function checkNumbers(root: string, violations: Violation[]): { baseline: Baseline; srcCppCount: number } {
  const wiki = path.join(root, "docs", "wiki", "tests.md");
  const content = readUtf8(wiki);
  const baseline = collectBaseline(root);
  const srcCppCount = walkFiles(path.join(root, "src")).filter((file) => file.endsWith(".cpp")).length;
  const rows = tableRows(content);
  const wikiFile = relOf(wiki);
  const alias = rows.find((row) => row.label.includes("生产别名"));
  const matrix = rows.find((row) => row.label.includes("能力矩阵"));
  const sources = rows.find((row) => row.label.includes("add_library 源文件"));
  if (alias === undefined || matrix === undefined || sources === undefined) {
    violations.push({ file: wikiFile, line: 1, rule: "numeric-drift", message: "数值核算总表缺少生产别名/能力矩阵/add_library 源文件三行" });
    return { baseline, srcCppCount };
  }
  expectNumber(alias.value, /^(\d+)/, "生产别名", EXPECTED.aliasCount, baseline.aliasCount, wikiFile, alias.line, violations);
  expectNumber(matrix.value, /(\d+)\s*catalog\s*行/, "能力矩阵 catalog 行", EXPECTED.catalogRowCount, baseline.catalogRowCount, wikiFile, matrix.line, violations);
  expectNumber(matrix.value, /(\d+)\s*域行/, "能力矩阵域行", EXPECTED.matrixRowCount, baseline.matrixRowCount, wikiFile, matrix.line, violations);
  expectNumber(sources.value, /^(\d+)/, "add_library 源文件", EXPECTED.srcCppCount, srcCppCount, wikiFile, sources.line, violations);
  if (baseline.rowsLength !== baseline.matrixRowCount) {
    violations.push({ file: "tests/data/capability_matrix.json", line: 1, rule: "numeric-drift", message: `rows 长度 ${baseline.rowsLength} 与 row_count ${baseline.matrixRowCount} 不一致` });
  }
  if (baseline.aliasCount !== EXPECTED.aliasCount || baseline.catalogRowCount !== EXPECTED.catalogRowCount || baseline.catalogTotal !== EXPECTED.catalogTotal || baseline.metaTotal !== EXPECTED.metaTotal) {
    violations.push({ file: "tests/data", line: 1, rule: "numeric-drift", message: `基线 JSON 数值漂移：alias_count=${baseline.aliasCount}, catalog_row_count=${baseline.catalogRowCount}, catalog_total=${baseline.catalogTotal}, meta_total=${baseline.metaTotal}` });
  }
  const inventory = collectInventory(root);
  const inventoryRel = "tests/data/test_inventory_baseline.json";
  checkDocNumber(content, /测试总数本轮实测为\s*(\d+)/, 1, "测试总数", [EXPECTED.testTotal, ...(inventory !== null ? [inventory.total] : [])], wikiFile, violations);
  checkDocNumber(content, /组合标签\s*`unit\|boundary`\s*本轮实测为\s*(\d+)/, 1, "组合标签 unit|boundary", [EXPECTED.testCombo, ...(inventory !== null ? [inventory.combo] : [])], wikiFile, violations);
  const layerRows = new Map<string, { value: number; line: number }>();
  content.split("\n").forEach((lineText, index) => {
    const rowMatch = lineText.match(/^\|\s*`([a-z_]+)`\s*\|\s*(\d+)\s*\|/);
    if (rowMatch !== null && !layerRows.has(rowMatch[1])) layerRows.set(rowMatch[1], { value: Number(rowMatch[2]), line: index + 1 });
  });
  for (const key of TEST_LAYER_ORDER) {
    const row = layerRows.get(key);
    if (row === undefined) {
      violations.push({ file: wikiFile, line: 1, rule: "numeric-drift", message: "七层标签表缺少 " + key });
    } else {
      expectCaptured(row.value, [EXPECTED_TEST_LAYERS[key], ...(inventory !== null ? [inventory.layers[key]] : [])], "七层 " + key, wikiFile, row.line, violations);
    }
  }
  if (inventory !== null) {
    if (inventory.total !== EXPECTED.testTotal) violations.push({ file: inventoryRel, line: 1, rule: "numeric-drift", message: "基线 total=" + inventory.total + "，期望=" + EXPECTED.testTotal });
    for (const key of TEST_LAYER_ORDER) {
      if (inventory.layers[key] !== EXPECTED_TEST_LAYERS[key]) violations.push({ file: inventoryRel, line: 1, rule: "numeric-drift", message: "基线层 " + key + "=" + inventory.layers[key] + "，期望=" + EXPECTED_TEST_LAYERS[key] });
    }
    if (inventory.combo !== EXPECTED.testCombo) violations.push({ file: inventoryRel, line: 1, rule: "numeric-drift", message: "基线组合=" + inventory.combo + "，期望=" + EXPECTED.testCombo });
    const layerSum = TEST_LAYER_ORDER.reduce((sum, key) => sum + inventory.layers[key], 0);
    if (layerSum !== inventory.total) violations.push({ file: inventoryRel, line: 1, rule: "numeric-drift", message: "基线七层之和=" + layerSum + " 与 total=" + inventory.total + " 不一致" });
    if (inventory.combo !== inventory.layers.unit + inventory.layers.boundary) violations.push({ file: inventoryRel, line: 1, rule: "numeric-drift", message: "基线组合与 unit+boundary 之和不一致" });
  }
  return { baseline, srcCppCount };
}

function scan(root: string): ScanResult {
  const violations: Violation[] = [];
  const references = checkReferences(root, violations);
  const releaseLinks = checkReleaseNoteLinks(root, violations);
  checkToolPages(root, violations);
  checkToolSurfaceNumbers(root, violations);
  checkIndex(root, violations);
  checkVersions(root, violations);
  const numeric = checkNumbers(root, violations);
  return { violations, references, releaseLinks, ...numeric };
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
  process.stdout.write(`wiki-guard OK (${result.references} path references, ${result.releaseLinks} release-note links, alias=${result.baseline.aliasCount}, catalog=${result.baseline.catalogTotal}, catalog_rows=${result.baseline.catalogRowCount}, src_cpp=${result.srcCppCount})\n`);
  return 0;
}
type Fixture = {
  wikiPages?: Record<string, string>;
  skills?: Record<string, string>;
  releaseNotes?: Record<string, string>;
  toolPages?: Record<string, string>;
  toolBaseline?: Record<string, unknown>;
  catalogTotal?: number;
  metaTotal?: number;
  aliasCount?: number;
  wikiAliasCount?: number;
  catalogRowCount?: number;
  wikiCatalogRowCount?: number;
  matrixRowCount?: number;
  srcCppCount?: number;
  wikiSrcCppCount?: number;
  rootFiles?: Record<string, string>;
  version?: string;
  testTotal?: number;
  wikiTestTotal?: number;
  testCombo?: number;
  wikiTestCombo?: number;
  testLayers?: Partial<Record<string, number>>;
  wikiTestLayers?: Partial<Record<string, number>>;
  surfaceTarget?: Record<string, unknown>;
  omitWiki?: boolean;
};

function writeFixture(root: string, fixture: Fixture): void {
  const write = (relative: string, content: string): void => {
    const target = path.join(root, relative);
    fs.mkdirSync(path.dirname(target), { recursive: true });
    fs.writeFileSync(target, content, "utf8");
  };
  const aliasValue = fixture.aliasCount ?? EXPECTED.aliasCount;
  const catalogValue = fixture.catalogRowCount ?? EXPECTED.catalogRowCount;
  const matrixValue = fixture.matrixRowCount ?? EXPECTED.matrixRowCount;
  const srcValue = fixture.srcCppCount ?? EXPECTED.srcCppCount;
  const wikiAliasValue = fixture.wikiAliasCount ?? aliasValue;
  const wikiCatalogValue = fixture.wikiCatalogRowCount ?? catalogValue;
  const wikiSrcValue = fixture.wikiSrcCppCount ?? srcValue;
  const tick = String.fromCharCode(96);
  const effectiveLayers: Record<string, number> = { ...EXPECTED_TEST_LAYERS };
  for (const [key, value] of Object.entries(fixture.testLayers ?? {})) {
    if (value !== undefined) effectiveLayers[key] = value;
  }
  const inventoryTotal = fixture.testTotal ?? EXPECTED.testTotal;
  const wikiTestTotal = fixture.wikiTestTotal ?? inventoryTotal;
  const inventoryCombo = fixture.testCombo ?? ((effectiveLayers.unit ?? 0) + (effectiveLayers.boundary ?? 0));
  const wikiTestCombo = fixture.wikiTestCombo ?? inventoryCombo;
  const layerRowLines = TEST_LAYER_ORDER.map((key) => "| " + tick + key + tick + " | " + (fixture.wikiTestLayers?.[key] ?? effectiveLayers[key]) + " |");
  const table = [
    "# 数值核算总表",
    "",
    "## 注册测试总数",
    "",
    "测试总数本轮实测为 " + wikiTestTotal + "。",
    "",
    "## 七层标签与分层计数",
    "",
    "| 标签 | 本轮实测计数 |",
    "| --- | --- |",
    ...layerRowLines,
    "",
    "## 组合标签",
    "",
    "组合标签 " + tick + "unit|boundary" + tick + " 本轮实测为 " + wikiTestCombo + "，等于两层之和。",
    "",
    "## 数值核算总表",
    "",
    "| 条目 | 当前数值 | 复算命令 | 结论 |",
    "| --- | --- | --- | --- |",
    `| 生产别名 | ${wikiAliasValue}（说明） | 命令 | 一致 |`,
    `| 能力矩阵 | ${matrixValue} 域行 / ${wikiCatalogValue} catalog 行；mapped 315 / kept 251 / missing 0 | 命令 | 一致 |`,
    `| add_library 源文件 | ${wikiSrcValue} 个 ${tick}.cpp${tick} | 命令 | 一致 |`,
  ].join("\n");
  if (!fixture.omitWiki) write("docs/wiki/tests.md", table);
  for (const [relative, content] of Object.entries(fixture.wikiPages ?? {})) write(`docs/wiki/${relative}`, content);
  for (const [relative, content] of Object.entries(fixture.skills ?? {})) write(`.agents/skills/${relative}`, content);
  for (const [relative, content] of Object.entries(fixture.releaseNotes ?? {})) write(`docs/release-notes/${relative}`, content);
  for (const [relative, content] of Object.entries(fixture.toolPages ?? {})) write(`docs/wiki/modules/${relative}`, content);
  const defaultBaseline = {
    alias_count: aliasValue,
    catalog_total: fixture.catalogTotal ?? EXPECTED.catalogTotal,
    meta_total: fixture.metaTotal ?? EXPECTED.metaTotal,
    domain_total: EXPECTED.domainTotal,
    system_total: EXPECTED.systemTotal,
    domain_count: EXPECTED.domainCount,
    schema_non_empty: EXPECTED.schemaNonEmpty,
    schema_empty: EXPECTED.schemaEmpty,
    strict_redundant_count: EXPECTED.strictRedundant,
    by_side_effect: { None: 147, WritesScene: 29, Destructive: 7, ModifiesWindow: 20, WritesFile: 21, WritesConfig: 8, CodeExecute: 5, ShowsAlert: 4, Process: 5, GameRuntime: 7 },
    domain_by_side_effect: { None: 144, WritesScene: 29, Destructive: 7, ModifiesWindow: 20, WritesFile: 21, WritesConfig: 8, CodeExecute: 4, ShowsAlert: 4, Process: 5, GameRuntime: 7 },
  };
  write("tests/data/tool_catalog_baseline.json", JSON.stringify(fixture.toolBaseline === undefined ? defaultBaseline : { ...defaultBaseline, ...fixture.toolBaseline }));
  write("tests/data/capability_matrix.json", JSON.stringify({ row_count: matrixValue, catalog_row_count: catalogValue, rows: new Array(matrixValue).fill({}) }));
  write("devtools/render-tools-pages.ts", "// fixture placeholder\n");
  write("tests/data/test_inventory_baseline.json", JSON.stringify({ schema: 1, total: inventoryTotal, layers: effectiveLayers, groups: { "unit|boundary": inventoryCombo } }));
  const defaultTarget = { catalog_current: EXPECTED.catalogTotal, catalog_target: EXPECTED.catalogTarget, catalog_expected: EXPECTED.catalogTarget, catalog_target_range: [EXPECTED.targetRangeMin, EXPECTED.targetRangeMax], domain_current_total: EXPECTED.domainTotal, strict_prune_count: EXPECTED.strictRedundant };
  write("tests/data/tool_surface_target.json", JSON.stringify({ ...defaultTarget, ...(fixture.surfaceTarget ?? {}) }));
  write("VERSION", (fixture.version ?? "0.4.1-dev") + "\n");
  for (const [relative, content] of Object.entries(fixture.rootFiles ?? {})) write(relative, content);
  for (let i = 0; i < srcValue; i += 1) write(`src/probe_${i}.cpp`, "");
}

type Case = {
  name: string;
  fixture: Fixture;
  expected: string[];
};

function selfTest(): number {
  const tick = String.fromCharCode(96);
  const toolPageFrontmatter = "---\ntype: wiki\n---\n\n";
  const alignedBaseline = {
    domain_total: 3,
    by_domain: { Scene: 2, Debug: 1 },
    tools: [
      { name: "create_scene", domain: "Scene", side_effect: "WritesScene" },
      { name: "get_scene", domain: "Scene", side_effect: "None" },
      { name: "print_debug_log", domain: "Debug", side_effect: "None" },
    ],
    alias_mappings: [{ name: "log_debug", canonical: "print_debug_log" }],
  };
  const alignedToolPageA = toolPageFrontmatter + renderToolPageBody(alignedBaseline, "A");
  const alignedToolPageB = toolPageFrontmatter + renderToolPageBody(alignedBaseline, "B");
  const sideEffectBaseline = {
    domain_total: 1,
    by_domain: { Scene: 1 },
    tools: [{ name: "create_scene", domain: "Scene", side_effect: "WritesScene" }],
    alias_mappings: [],
  };
  const sideEffectToolPageA = toolPageFrontmatter + renderToolPageBody(sideEffectBaseline, "A");
  const sideEffectToolPageB = (toolPageFrontmatter + renderToolPageBody(sideEffectBaseline, "B")).replace("| `create_scene` | WritesScene |", "| `create_scene` | None |");
  const missingDomainBaseline = {
    domain_total: 2,
    by_domain: { Scene: 1, Debug: 1 },
    tools: [
      { name: "create_scene", domain: "Scene", side_effect: "WritesScene" },
      { name: "print_debug_log", domain: "Debug", side_effect: "None" },
    ],
    alias_mappings: [],
  };
  const missingDomainToolPageA = toolPageFrontmatter + renderToolPageBody(missingDomainBaseline, "A");
  const missingDomainToolPageB = toolPageFrontmatter + renderToolPageBody({ by_domain: { Debug: 1 }, tools: [{ name: "print_debug_log", domain: "Debug", side_effect: "None" }], alias_mappings: [] }, "B");
  const handEditedToolPageA = alignedToolPageA.replace("守卫只校验", "守卫仅校验");
  const cases: Case[] = [
    { name: "clean", fixture: {}, expected: [] },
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
    { name: "document alias drift", fixture: { wikiAliasCount: EXPECTED.aliasCount - 1 }, expected: ["numeric-drift"] },
    { name: "baseline alias drift", fixture: { aliasCount: EXPECTED.aliasCount + 1 }, expected: ["numeric-drift"] },
    { name: "document catalog drift", fixture: { wikiCatalogRowCount: EXPECTED.catalogRowCount - 1 }, expected: ["numeric-drift"] },
    { name: "baseline catalog drift", fixture: { catalogRowCount: EXPECTED.catalogRowCount + 1 }, expected: ["numeric-drift"] },
    { name: "document src count drift", fixture: { wikiSrcCppCount: EXPECTED.srcCppCount - 1 }, expected: ["numeric-drift"] },
    { name: "disk src count drift", fixture: { srcCppCount: EXPECTED.srcCppCount + 1, wikiSrcCppCount: EXPECTED.srcCppCount }, expected: ["numeric-drift"] },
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
      name: "tool pages aligned",
      fixture: {
        toolBaseline: alignedBaseline,
        toolPages: {
          "tools_ops_a.md": alignedToolPageA,
          "tools_ops_b.md": alignedToolPageB,
        },
      },
      expected: [],
    },
    {
      name: "tool page hand edit not generated",
      fixture: {
        toolBaseline: alignedBaseline,
        toolPages: {
          "tools_ops_a.md": handEditedToolPageA,
          "tools_ops_b.md": alignedToolPageB,
        },
      },
      expected: ["tool-page-not-generated"],
    },
    {
      name: "tool page side effect drift",
      fixture: {
        toolBaseline: sideEffectBaseline,
        toolPages: {
          "tools_ops_a.md": sideEffectToolPageA,
          "tools_ops_b.md": sideEffectToolPageB,
        },
      },
      expected: ["tool-page-drift", "tool-page-not-generated"],
    },
    {
      name: "tool page missing domain",
      fixture: {
        toolBaseline: missingDomainBaseline,
        toolPages: {
          "tools_ops_a.md": missingDomainToolPageA,
          "tools_ops_b.md": missingDomainToolPageB,
        },
      },
      expected: ["tool-page-drift", "tool-page-not-generated"],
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
      fixture: { wikiPages: { "index.md": "# 导航\n\n| 页面 |\n| --- |\n| [index.md](index.md) |\n| [tests.md](tests.md) |\n" } },
      expected: [],
    },
    {
      name: "index missing page",
      fixture: { wikiPages: { "index.md": "# 导航\n\n| 页面 |\n| --- |\n| [tests.md](tests.md) |\n" } },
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
    { name: "document test total drift", fixture: { wikiTestTotal: EXPECTED.testTotal - 1 }, expected: ["numeric-drift"] },
    { name: "baseline layer drift", fixture: { testLayers: { unit: EXPECTED_TEST_LAYERS.unit + 1 } }, expected: ["numeric-drift"] },
    { name: "document layer drift", fixture: { wikiTestLayers: { guard: EXPECTED_TEST_LAYERS.guard - 1 } }, expected: ["numeric-drift"] },
    { name: "document combo drift", fixture: { wikiTestCombo: EXPECTED.testCombo - 1 }, expected: ["numeric-drift"] },
    {
      name: "overview total drift",
      fixture: { wikiPages: { "overview.md": "# 定位\n\n目录总数为 252，其中域工具 249、元工具 3、系统工具 1；域数为 37。\n" } },
      expected: ["numeric-drift"],
    },
    {
      name: "tool surface range drift",
      fixture: { wikiPages: { "tool_surface_baseline.md": "# 基线\n\n目标区间为 252 到 309。\n" } },
      expected: ["numeric-drift"],
    },
    {
      name: "side effect table drift",
      fixture: { wikiPages: { "tool_surface_conventions.md": "# 约定\n\n| side_effect | 计数 |\n| --- | --- |\n| " + tick + "None" + tick + " | 146 |\n" } },
      expected: ["numeric-drift"],
    },
    {
      name: "base design schema drift",
      fixture: { wikiPages: { "tool_base_design.md": "# 设计\n\n本轮基线有模式 235 个、无模式 17 个。\n" } },
      expected: ["numeric-drift"],
    },
    {
      name: "build cpp count drift",
      fixture: { wikiPages: { "build.md": "# 构建\n\n本轮实测 " + tick + ".cpp" + tick + " 文件数为 169。\n" } },
      expected: ["numeric-drift"],
    },
    {
      name: "tool surface numbers aligned",
      fixture: {
        wikiPages: {
          "overview.md": "# 项目定位\n\n当轮目录总数为 253，其中域工具 249、元工具 3、系统工具 1；域数为 37。\n",
          "tool_surface_baseline.md": "# 工具面基线数据\n\n目录总数 253 等于域工具 249 加元工具 3 加系统工具 1；37 个域的工具数之和等于 249。\n\n当前值 " + tick + "catalog_current" + tick + " 为 253，目标值 " + tick + "catalog_target" + tick + " 与期望值 " + tick + "catalog_expected" + tick + " 均为 280，目标区间为 252 到 308。\n\n能力矩阵：行数 564，唯一工具 564，另有目录行 568 与严格冗余 32。\n",
          "tool_surface_conventions.md": "# 约定\n\n目录口径下副作用分布共 10 类，合计 253：\n\n| side_effect | 计数 |\n| --- | --- |\n| " + tick + "None" + tick + " | 147 |\n| " + tick + "WritesScene" + tick + " | 29 |\n| " + tick + "Destructive" + tick + " | 7 |\n| " + tick + "ModifiesWindow" + tick + " | 20 |\n| " + tick + "WritesFile" + tick + " | 21 |\n| " + tick + "WritesConfig" + tick + " | 8 |\n| " + tick + "CodeExecute" + tick + " | 5 |\n| " + tick + "ShowsAlert" + tick + " | 4 |\n| " + tick + "Process" + tick + " | 5 |\n| " + tick + "GameRuntime" + tick + " | 7 |\n\n仅域工具口径下，" + tick + "None" + tick + " 为 144 且 " + tick + "CodeExecute" + tick + " 为 4，其余以基线为准。\n",
          "tool_base_design.md": "# 设计\n\n统计基于基线数据：本轮基线有模式 236 个、无模式 17 个。\n",
          "build.md": "# 构建\n\n本轮实测 " + tick + ".cpp" + tick + " 文件数为 171。\n",
        },
      },
      expected: [],
    },
  ];
  for (const testCase of cases) {
    const root = fs.mkdtempSync(path.join(os.tmpdir(), "gda-wiki-guard-"));
    try {
      writeFixture(root, testCase.fixture);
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
