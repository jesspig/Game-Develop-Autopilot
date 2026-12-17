import fs from "node:fs";
import path from "node:path";

import { PROJECT_ROOT } from "../lib/config";

export type ToolAuditOptions = {
  json: boolean;
  baseline: boolean;
  report: boolean;
  out: string | null;
};

type ToolRecord = {
  name: string;
  category: string;
  domain: string;
  side_effect: string;
  flags: string[];
  param_count: number | null;
  has_action_schema?: boolean;
  source: string;
  line: number;
};

const DOMAINS_DIR = path.join(PROJECT_ROOT, "src", "tools", "domains");
const REGISTER_ALL = path.join(PROJECT_ROOT, "src", "tools", "base", "register_all.cpp");
const DATA_DIR = path.join(PROJECT_ROOT, "tests", "data");
const BASELINE_PATH = path.join(DATA_DIR, "tool_catalog_baseline.json");

const DOMAIN_LABELS: Record<string, string> = {
  analyze: "Analysis",
  api: "Api",
  animation: "Animation",
  audio: "Audio",
  capture: "Capture",
  config: "Config",
  csharp_bridge: "C#",
  debug: "Debug",
  debugger: "Debugger",
  image: "Image",
  mesh: "Mesh",
  display: "Display",
  doc: "Docs",
  editor: "Editor",
  game: "Game",
  gridmap: "GridMap",
  group: "Group",
  input: "Input",
  input_map: "InputMap",
  log: "Log",
  monitor: "Monitor",
  nav: "Nav",
  os: "OS",
  physics: "Physics",
  property: "Properties",
  render: "Render",
  resource: "Resources",
  scene: "Scene",
  scene_tree: "SceneTree",
  script: "Scripts",
  spriteframes: "SpriteFrames",
  test: "Testing",
  text: "Text",
  theme: "Theme",
  tilemap: "TileMap",
  tileset: "Tileset",
  tween: "Tween",
};

const META_TOOLS_WITH_PARAMS = new Set([
  "search_tools",
  "get_tool_detail",
  "code_execute",
]);

const MUTATION_PREFIXES = [
  "remove_",
  "delete_",
  "destroy_",
  "free_",
  "quit_",
  "restart_",
  "run_",
  "execute_",
  "launch_",
  "play_",
  "stop_",
  "press_",
  "click_",
  "type_",
  "inject_",
  "bake_",
  "import_",
  "reimport_",
  "export_",
  "move_",
  "rename_",
  "duplicate_",
  "instantiate_",
  "connect_",
  "disconnect_",
  "send_",
  "write_",
  "save_",
];

function relativeToRoot(file: string): string {
  return path.relative(PROJECT_ROOT, file).split(path.sep).join("/");
}

function findBlockEnd(text: string, open: number): number {
  if (text[open] !== "{") throw new Error(`expected '{' at offset ${open}`);
  let depth = 0;
  let state: "code" | "line" | "block" | "string" | "char" = "code";
  for (let index = open; index < text.length; index += 1) {
    const char = text[index];
    const next = text[index + 1];
    if (state === "line") {
      if (char === "\n") state = "code";
      continue;
    }
    if (state === "block") {
      if (char === "*" && next === "/") {
        state = "code";
        index += 1;
      }
      continue;
    }
    if (state === "string" || state === "char") {
      if (char === "\\") {
        index += 1;
        continue;
      }
      if ((state === "string" && char === "\"") || (state === "char" && char === "'")) {
        state = "code";
      }
      continue;
    }
    if (char === "/" && next === "/") {
      state = "line";
      index += 1;
      continue;
    }
    if (char === "/" && next === "*") {
      state = "block";
      index += 1;
      continue;
    }
    if (char === "\"") {
      state = "string";
      continue;
    }
    if (char === "'") {
      state = "char";
      continue;
    }
    if (char === "{") {
      depth += 1;
      continue;
    }
    if (char === "}") {
      depth -= 1;
      if (depth === 0) return index;
    }
  }
  throw new Error(`unbalanced block starting at offset ${open}`);
}

function splitTopLevel(body: string): string[] {
  const parts: string[] = [];
  const stack: string[] = [];
  let start = 0;
  let state: "code" | "line" | "block" | "string" | "char" = "code";
  for (let index = 0; index < body.length; index += 1) {
    const char = body[index];
    const next = body[index + 1];
    if (state === "line") {
      if (char === "\n") state = "code";
      continue;
    }
    if (state === "block") {
      if (char === "*" && next === "/") {
        state = "code";
        index += 1;
      }
      continue;
    }
    if (state === "string" || state === "char") {
      if (char === "\\") {
        index += 1;
        continue;
      }
      if ((state === "string" && char === "\"") || (state === "char" && char === "'")) {
        state = "code";
      }
      continue;
    }
    if (char === "/" && next === "/") {
      state = "line";
      index += 1;
      continue;
    }
    if (char === "/" && next === "*") {
      state = "block";
      index += 1;
      continue;
    }
    if (char === "\"") {
      state = "string";
      continue;
    }
    if (char === "'") {
      state = "char";
      continue;
    }
    if (char === "{" || char === "(" || char === "[") {
      stack.push(char);
      continue;
    }
    if (char === "}" || char === ")" || char === "]") {
      stack.pop();
      continue;
    }
    if (char === "," && stack.length === 0) {
      parts.push(body.slice(start, index).trim());
      start = index + 1;
    }
  }
  parts.push(body.slice(start).trim());
  return parts.filter((part) => part.length > 0);
}

function decodeCppString(raw: string): string {
  const escapes: Record<string, string> = {
    n: "\n",
    r: "\r",
    t: "\t",
    "0": "\0",
    "\"": "\"",
    "\\": "\\",
  };
  return raw.replace(/\\(.)/g, (_, char: string) => escapes[char] ?? char);
}

function parseStringLiterals(field: string): string[] {
  const values: string[] = [];
  for (let index = 0; index < field.length; index += 1) {
    if (field[index] !== "\"") continue;
    let raw = "";
    index += 1;
    while (index < field.length) {
      const char = field[index];
      if (char === "\\") {
        raw += char;
        index += 1;
        if (index < field.length) raw += field[index];
        index += 1;
        continue;
      }
      if (char === "\"") break;
      raw += char;
      index += 1;
    }
    values.push(decodeCppString(raw));
  }
  return values;
}

function parseFlags(field: string): string[] {
  const flags: string[] = [];
  for (const match of field.matchAll(/tool_flags::(k[A-Za-z0-9_]+)/g)) {
    if (!flags.includes(match[1])) flags.push(match[1]);
  }
  return flags;
}

function countTopLevelEntries(body: string): number {
  let count = 0;
  let depth = 0;
  let state: "code" | "line" | "block" | "string" | "char" = "code";
  for (let index = 0; index < body.length; index += 1) {
    const char = body[index];
    const next = body[index + 1];
    if (state === "line") {
      if (char === "\n") state = "code";
      continue;
    }
    if (state === "block") {
      if (char === "*" && next === "/") {
        state = "code";
        index += 1;
      }
      continue;
    }
    if (state === "string" || state === "char") {
      if (char === "\\") {
        index += 1;
        continue;
      }
      if ((state === "string" && char === "\"") || (state === "char" && char === "'")) {
        state = "code";
      }
      continue;
    }
    if (char === "/" && next === "/") {
      state = "line";
      index += 1;
      continue;
    }
    if (char === "/" && next === "*") {
      state = "block";
      index += 1;
      continue;
    }
    if (char === "\"") {
      state = "string";
      continue;
    }
    if (char === "'") {
      state = "char";
      continue;
    }
    if (char === "{") {
      if (depth === 0) count += 1;
      depth += 1;
      continue;
    }
    if (char === "}") {
      depth -= 1;
    }
  }
  return count;
}

function parseParamCounts(text: string): Map<string, number> {
  const counts = new Map<string, number>();
  for (const match of text.matchAll(/const\s+std::vector<ParamSpec>\s+([A-Za-z_]\w*)\s*=\s*\{/g)) {
    const open = (match.index ?? 0) + match[0].length - 1;
    const end = findBlockEnd(text, open);
    counts.set(match[1], countTopLevelEntries(text.slice(open + 1, end)));
  }
  return counts;
}

type AliasMapping = { name: string; canonical: string; action: string };

function aliasActionOf(text: string): string {
  const helper = text.match(/_with_action\([^,]+,\s*"([^"]+)"\)/);
  if (helper) return helper[1];
  const assignment = text.match(/\["action"\]\s*=\s*util::JsonValue\("([^"]+)"\)/);
  return assignment ? assignment[1] : "";
}

function parseAliasMappings(text: string): AliasMapping[] {
  const mappings: AliasMapping[] = [];
  let searchFrom = 0;
  while (true) {
    const index = text.indexOf("ToolAlias{", searchFrom);
    if (index < 0) break;
    const open = index + "ToolAlias".length;
    const end = findBlockEnd(text, open);
    const fields = splitTopLevel(text.slice(open + 1, end));
    if (fields.length >= 2) {
      const names = parseStringLiterals(fields[0]);
      const canonicals = parseStringLiterals(fields[1]);
      if (names.length === 0 || canonicals.length === 0) {
        throw new Error(`ToolAlias at offset ${index} has no string name/canonical`);
      }
      mappings.push({
        name: names[0],
        canonical: canonicals[0],
        action: fields.length >= 3 ? aliasActionOf(fields[2]) : "",
      });
    }
    searchFrom = end + 1;
  }
  for (const match of text.matchAll(
    /[A-Za-z_]\w*_alias\s*\(\s*"([^"]+)"\s*,\s*"([^"]+)"(?:\s*,\s*"([^"]+)")?/g,
  )) {
    mappings.push({
      name: match[1],
      canonical: match[2],
      action: match[3] ?? "",
    });
  }
  for (const match of text.matchAll(
    /physics_query_alias\s*\(\s*"([^"]+)"\s*,\s*[23]\s*,\s*"([^"]+)"/g,
  )) {
    mappings.push({
      name: match[1],
      canonical: "physics_query",
      action: match[2],
    });
  }
  return mappings;
}

function extractCallArgument(text: string, open: number): { arg: string; end: number } {
  const backslash = String.fromCharCode(92);
  let depth = 0;
  let state: "code" | "string" | "char" = "code";
  for (let index = open; index < text.length; index += 1) {
    const char = text[index];
    if (state === "string" || state === "char") {
      if (char === backslash) { index += 1; continue; }
      if ((state === "string" && char === '"') || (state === "char" && char === "'")) state = "code";
      continue;
    }
    if (char === '"') { state = "string"; continue; }
    if (char === "'") { state = "char"; continue; }
    if (char === "(") { depth += 1; continue; }
    if (char === ")") {
      depth -= 1;
      if (depth === 0) return { arg: text.slice(open + 1, index), end: index + 1 };
    }
  }
  throw new Error("unbalanced call argument");
}

type BuilderArgs = Record<string, string>;

function deriveFlags(sideEffect: string, explicitFlags: string[]): string[] {
  const flags: string[] = [];
  if (sideEffect !== "None") flags.push("kMutating");
  for (const flag of explicitFlags) {
    if (!flags.includes(flag)) flags.push(flag);
  }
  if (sideEffect === "WritesScene" && !flags.includes("kUndoable")) flags.push("kUndoable");
  return flags;
}

function parseBuilderArgs(text: string, start: number, end: number): BuilderArgs {
  const args: BuilderArgs = {};
  const methods = ["name", "desc", "category", "tags", "side_effect", "flags", "params", "handler", "raw_schema", "aliases", "examples", "risk"];
  const chain = text.slice(start, end);
  for (const method of methods) {
    const match = new RegExp("\\." + method + "\\(").exec(chain);
    if (match === null) continue;
    const open = (match.index ?? 0) + match[0].length - 1;
    args[method] = extractCallArgument(chain, open).arg.trim();
  }
  return args;
}

function recordFromBuilder(
  args: BuilderArgs,
  line: number,
  source: string,
  domain: string,
  paramCounts: Map<string, number>,
): ToolRecord {
  if (args.name === undefined || args.category === undefined) {
    throw new Error(source + ":" + line + ": builder spec lacks name or category");
  }
  const names = parseStringLiterals(args.name);
  const categories = parseStringLiterals(args.category);
  if (names.length === 0 || categories.length === 0) {
    throw new Error(source + ":" + line + ": builder spec name/category is not a string literal");
  }
  let paramCount: number | null = null;
  const params = args.params;
  if (params !== undefined) {
    if (params.startsWith("{")) {
      const open = params.indexOf("{");
      const close = findBlockEnd(params, open);
      paramCount = countTopLevelEntries(params.slice(open + 1, close));
    } else {
      const resolved = paramCounts.get(params);
      if (resolved === undefined) {
        throw new Error(source + ":" + line + ": unknown ParamSpec vector " + params);
      }
      paramCount = resolved;
    }
  }
  const sideEffectMatch = (args.side_effect ?? "").match(/SideEffect::([A-Za-z0-9_]+)/);
  const sideEffect = sideEffectMatch ? sideEffectMatch[1] : "None";
  return {
    name: names[0],
    category: categories[0],
    domain,
    side_effect: sideEffect,
    flags: deriveFlags(sideEffect, parseFlags(args.flags ?? "")),
    param_count: paramCount,
    has_action_schema: (args.raw_schema ?? "").includes("build_action_schema("),
    source,
    line,
  };
}

function parseToolSpecs(
  text: string,
  source: string,
  domain: string,
  paramCounts: Map<string, number>,
): ToolRecord[] {
  const records: ToolRecord[] = [];
  let builderFrom = 0;
  while (true) {
    const start = text.indexOf("ToolSpec::builder()", builderFrom);
    if (start < 0) break;
    const end = text.indexOf(".build()", start);
    if (end < 0) throw new Error(source + ": unbalanced ToolSpec::builder chain");
    const line = text.slice(0, start).split("\n").length;
    const args = parseBuilderArgs(text, start + "ToolSpec::builder()".length, end);
    const record = recordFromBuilder(args, line, source, domain, paramCounts);
    const before = text.slice(Math.max(0, start - 160), start);
    record.has_action_schema = record.has_action_schema === true ||
      /[A-Za-z_]\w*_action_spec\(\s*$/.test(before);
    records.push(record);
    builderFrom = end + ".build()".length;
  }
  let searchFrom = 0;
  while (true) {
    const index = text.indexOf("ToolSpec{", searchFrom);
    if (index < 0) break;
    const open = index + "ToolSpec".length;
    const end = findBlockEnd(text, open);
    const fields = splitTopLevel(text.slice(open + 1, end));
    const line = text.slice(0, index).split("\n").length;
    if (fields.length < 8) {
      throw new Error(`${source}:${line}: ToolSpec block has ${fields.length} fields, expected at least 8`);
    }
    const names = parseStringLiterals(fields[0]);
    const categories = parseStringLiterals(fields[2]);
    if (names.length === 0 || categories.length === 0) {
      throw new Error(`${source}:${line}: ToolSpec name/category is not a string literal`);
    }
    const paramsField = fields[6].trim();
    let paramCount: number | null = null;
    if (paramsField.startsWith("{")) {
      const paramsOpen = fields[6].indexOf("{");
      const paramsEnd = findBlockEnd(fields[6], paramsOpen);
      paramCount = countTopLevelEntries(fields[6].slice(paramsOpen + 1, paramsEnd));
    } else if (paramsField.length > 0) {
      const resolved = paramCounts.get(paramsField);
      if (resolved === undefined) {
        throw new Error(`${source}:${line}: unknown ParamSpec vector ${paramsField}`);
      }
      paramCount = resolved;
    }
    const sideEffectMatch = fields[4].match(/SideEffect::([A-Za-z0-9_]+)/);
    records.push({
      name: names[0],
      category: categories[0],
      domain,
      side_effect: sideEffectMatch ? sideEffectMatch[1] : "None",
      flags: parseFlags(fields[5]),
      param_count: paramCount,
      has_action_schema:
        /[A-Za-z_]\w*_action_spec\(\s*$/.test(
          text.slice(Math.max(0, index - 160), index),
        ) ||
        fields.some((field) => field.includes("build_action_schema(")),
      source,
      line,
    });
    searchFrom = end + 1;
  }
  return records;
}

function parseSystemSpecs(text: string): { meta: ToolRecord[]; system: ToolRecord[] } {
  const meta: ToolRecord[] = [];
  const system: ToolRecord[] = [];
  const source = relativeToRoot(REGISTER_ALL);
  let builderFrom = 0;
  while (true) {
    const start = text.indexOf("ToolSpec::builder()", builderFrom);
    if (start < 0) break;
    const end = text.indexOf(".build()", start);
    if (end < 0) throw new Error(source + ": unbalanced ToolSpec::builder chain");
    const line = text.slice(0, start).split("\n").length;
    const args = parseBuilderArgs(text, start + "ToolSpec::builder()".length, end);
    const record = recordFromBuilder(args, line, source, "System", new Map());
    if (record.flags.includes("kMeta")) {
      record.domain = "Meta";
      meta.push(record);
    } else {
      system.push(record);
    }
    builderFrom = end + ".build()".length;
  }
  let searchFrom = 0;
  while (true) {
    const index = text.indexOf("ToolSpec spec{", searchFrom);
    if (index < 0) break;
    const open = index + "ToolSpec spec".length;
    const end = findBlockEnd(text, open);
    const fields = splitTopLevel(text.slice(open + 1, end));
    const line = text.slice(0, index).split("\n").length;
    if (fields.length < 4) {
      throw new Error(`${source}:${line}: system ToolSpec block has ${fields.length} fields, expected at least 4`);
    }
    const names = parseStringLiterals(fields[0]);
    const categories = parseStringLiterals(fields[2]);
    if (names.length === 0 || categories.length === 0) {
      throw new Error(`${source}:${line}: system ToolSpec name/category is not a string literal`);
    }
    const nextIndex = text.indexOf("ToolSpec spec{", end + 1);
    const tail = text.slice(end + 1, nextIndex < 0 ? text.length : nextIndex);
    const sideEffectMatch = tail.match(/spec\.side_effect\s*=\s*SideEffect::([A-Za-z0-9_]+)/);
    const flagsMatch = tail.match(/spec\.flags\s*=\s*([^;]+);/);
    const record: ToolRecord = {
      name: names[0],
      category: categories[0],
      domain: "System",
      side_effect: sideEffectMatch ? sideEffectMatch[1] : "None",
      flags: flagsMatch ? parseFlags(flagsMatch[1]) : [],
      param_count: null,
      source,
      line,
    };
    if (record.flags.includes("kMeta")) {
      record.domain = "Meta";
      meta.push(record);
    } else {
      system.push(record);
    }
    searchFrom = end + 1;
  }
  return { meta, system };
}

function countValues<T extends string>(values: T[]): Record<string, number> {
  const counts: Record<string, number> = {};
  for (const value of values) counts[value] = (counts[value] ?? 0) + 1;
  return counts;
}

function buildAudit() {
  const dirs = fs
    .readdirSync(DOMAINS_DIR, { withFileTypes: true })
    .filter((entry) => entry.isDirectory())
    .map((entry) => entry.name)
    .sort();
  const unknownDomains = dirs.filter((name) => DOMAIN_LABELS[name] === undefined);
  if (unknownDomains.length > 0) {
    throw new Error(`unknown domains without target labels: ${unknownDomains.join(", ")}`);
  }

  const domainTools: ToolRecord[] = [];
  const domainOrder: string[] = [];
  const aliasMappings: AliasMapping[] = [];
  for (const dir of dirs) {
    const file = path.join(DOMAINS_DIR, dir, `${dir}_tools.hpp`);
    const source = relativeToRoot(file);
    const text = fs.readFileSync(file, "utf8");
    const paramCounts = parseParamCounts(text);
    const records = parseToolSpecs(text, source, DOMAIN_LABELS[dir], paramCounts);
    domainOrder.push(DOMAIN_LABELS[dir]);
    domainTools.push(...records);
    aliasMappings.push(...parseAliasMappings(text));
  }

  const registerText = fs.readFileSync(REGISTER_ALL, "utf8");
  aliasMappings.push(...parseAliasMappings(registerText));
  const { meta, system } = parseSystemSpecs(registerText);
  const allTools = [...domainTools, ...system, ...meta];
  const names = allTools.map((tool) => tool.name);
  const toolNameSet = new Set(names);
  const uniqueAliasMappings = [
    ...new Map(aliasMappings.map((mapping) => [mapping.name, mapping])).values(),
  ].filter((mapping) => !toolNameSet.has(mapping.name));
  const aliasNames = uniqueAliasMappings.map((mapping) => mapping.name);
  const duplicateNames = names.filter((name, index) => names.indexOf(name) !== index);
  if (duplicateNames.length > 0) {
    throw new Error(`duplicate tool names: ${[...new Set(duplicateNames)].join(", ")}`);
  }
  if (system.length !== 1) {
    throw new Error(`expected 1 system tool, found ${system.length}`);
  }
  const knownMetaNames = new Set(meta.map((tool) => tool.name));
  const missingMetaSchemas = [...META_TOOLS_WITH_PARAMS].filter(
    (name) => !knownMetaNames.has(name),
  );
  if (missingMetaSchemas.length > 0) {
    throw new Error(`meta schema set references missing tools: ${missingMetaSchemas.join(", ")}`);
  }
  const schemaCount = (tool: ToolRecord) =>
    (tool.param_count ?? 0) > 0 || tool.has_action_schema === true;
  const domainWithParams = domainTools.filter(schemaCount).length;
  const systemWithParams = system.filter(schemaCount).length;
  const metaWithParams = meta.filter((tool) => META_TOOLS_WITH_PARAMS.has(tool.name)).length;
  const schemaNonEmpty = domainWithParams + systemWithParams + metaWithParams;
  const duplicateAliases = aliasNames.filter(
    (name, index) => aliasNames.indexOf(name) !== index,
  );
  if (duplicateAliases.length > 0) {
    throw new Error(`duplicate aliases: ${[...new Set(duplicateAliases)].join(", ")}`);
  }

  const sideEffectReview = domainTools.filter(
    (tool) =>
      tool.side_effect === "None" &&
      MUTATION_PREFIXES.some((prefix) => tool.name.startsWith(prefix)),
  );

  const byDomain = Object.fromEntries(
    domainOrder.map((label) => [label, domainTools.filter((tool) => tool.domain === label).length]),
  );

  return {
    schema: 1,
    source: {
      domains: "src/tools/domains/*/*_tools.hpp",
      register_all: relativeToRoot(REGISTER_ALL),
    },
    catalog_total: allTools.length,
    domain_total: domainTools.length,
    meta_total: meta.length,
    system_total: system.length,
    domain_count: dirs.length,
    by_domain: byDomain,
    by_category: countValues(allTools.map((tool) => tool.category)),
    domain_by_category: countValues(domainTools.map((tool) => tool.category)),
    by_side_effect: countValues(allTools.map((tool) => tool.side_effect)),
    domain_by_side_effect: countValues(domainTools.map((tool) => tool.side_effect)),
    alias_count: aliasNames.length,
    alias_names: [...aliasNames].sort(),
    alias_mappings: [...uniqueAliasMappings].sort((a, b) =>
      a.name.localeCompare(b.name),
    ),
    schema_non_empty: schemaNonEmpty,
    schema_empty: allTools.length - schemaNonEmpty,
    tool_names: names,
    tools: domainTools,
    meta_tools: meta,
    system_tools: system,
    side_effect_review: sideEffectReview.map((tool) => ({
      name: tool.name,
      domain: tool.domain,
      side_effect: tool.side_effect,
      source: tool.source,
      line: tool.line,
    })),
  };
}

export function getCanonicalCatalog(): string[] {
  return [...buildAudit().tool_names];
}

function buildReport(audit: ReturnType<typeof buildAudit>) {
  return {
    schema: 1,
    source: audit.source,
    catalog: {
      total: audit.catalog_total,
      domain: audit.domain_total,
      meta: audit.meta_total,
      system: audit.system_total,
      domain_count: audit.domain_count,
    },
    alias_count: audit.alias_count,
    parameter_schema: {
      non_empty: audit.schema_non_empty,
      empty: audit.schema_empty,
    },
    by_domain: audit.by_domain,
    by_side_effect: audit.by_side_effect,
    domain_by_side_effect: audit.domain_by_side_effect,
  };
}

function sortedCounts(counts: Record<string, number>): Array<[string, number]> {
  return Object.entries(counts).sort(
    (a, b) => b[1] - a[1] || a[0].localeCompare(b[0]),
  );
}

function countTable(
  title: string,
  rows: Array<[string, number | string]>,
): string[] {
  return [
    `## ${title}`,
    "",
    "| Metric | Value |",
    "| --- | ---: |",
    ...rows.map(([name, value]) => `| ${name} | ${value} |`),
    "",
  ];
}

function renderReportText(report: ReturnType<typeof buildReport>): string {
  const { catalog, parameter_schema: schema } = report;
  const lines = [
    "# GDA tool surface audit report",
    "",
    `- source: ${report.source.domains}`,
    `- register_all: ${report.source.register_all}`,
    "",
    ...countTable("Catalog", [
      ["catalog_total", catalog.total],
      ["domain_total", catalog.domain],
      ["meta_total", catalog.meta],
      ["system_total", catalog.system],
      ["domain_count", catalog.domain_count],
      ["alias_count", report.alias_count],
      ["schema_non_empty", schema.non_empty],
      ["schema_empty", schema.empty],
    ]),
    ...countTable("Side effects (catalog)", sortedCounts(report.by_side_effect)),
    ...countTable(
      "Side effects (domain tools)",
      sortedCounts(report.domain_by_side_effect),
    ),
    "## Tools by domain",
    "",
    "| Domain | Count |",
    "| --- | ---: |",
    ...Object.entries(report.by_domain).map(([name, count]) => `| ${name} | ${count} |`),
    "",
  ];
  return lines.join("\n");
}

function writeJson(target: string, value: unknown): void {
  fs.mkdirSync(path.dirname(target), { recursive: true });
  fs.writeFileSync(target, `${JSON.stringify(value, null, 2)}\n`, "utf8");
}

function writeText(target: string, text: string): void {
  fs.mkdirSync(path.dirname(target), { recursive: true });
  fs.writeFileSync(target, text, "utf8");
}

function printSummary(audit: ReturnType<typeof buildAudit>): void {
  console.log(
    `[AUDIT] catalog=${audit.catalog_total} domain=${audit.domain_total} meta=${audit.meta_total} system=${audit.system_total}`,
  );
  console.log(
    `[AUDIT] domains=${audit.domain_count} aliases=${audit.alias_count} schema_non_empty=${audit.schema_non_empty} schema_empty=${audit.schema_empty}`,
  );
  console.log(`[AUDIT] baseline=${relativeToRoot(BASELINE_PATH)}`);
}

export function writeToolData() {
  const audit = buildAudit();
  writeJson(BASELINE_PATH, audit);
  return audit;
}

export function runToolAudit(options: ToolAuditOptions): number {
  const audit = buildAudit();
  if (options.report) {
    const report = buildReport(audit);
    const payload = options.json
      ? `${JSON.stringify(report, null, 2)}\n`
      : renderReportText(report);
    if (options.out !== null) {
      const outPath = path.resolve(options.out);
      writeText(outPath, payload);
      process.stderr.write(`[AUDIT] report written to ${relativeToRoot(outPath)}\n`);
    }
    process.stdout.write(payload);
    return 0;
  }
  if (options.json) {
    process.stdout.write(`${JSON.stringify(audit, null, 2)}\n`);
    return 0;
  }
  if (options.baseline) {
    writeJson(BASELINE_PATH, audit);
  }
  printSummary(audit);
  return 0;
}
