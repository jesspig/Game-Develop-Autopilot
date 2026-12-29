import fs from "node:fs";
import path from "node:path";

import { projectLocalCli } from "./project_cli";

interface Capability {
  ref_dimensions: string[];
  locator_overrides?: Record<string, { member_required?: boolean; what?: string[]; target?: string }>;
  what?: string[];
  members: string[];
  member_required: boolean;
  value_required: boolean;
  args_required?: boolean;
  confirm_refs: string[];
  confirm: boolean;
  flags: string[];
}

interface CliContractData {
  commands: string[];
  global_flags: string[];
  local_flags: Record<string, string[]>;
  envelope_keys: string[];
  capabilities: Record<string, Capability>;
}

function cliExecutable(root: string): string {
  const exeArg = process.argv.indexOf("--exe");
  const fromArg = exeArg === -1 ? undefined : process.argv[exeArg + 1];
  const fromEnv = process.env.GDA_CLI_EXE;
  const candidate = fromArg ?? (fromEnv !== undefined && fromEnv !== "" ? fromEnv : undefined);
  const preferred = process.platform === "win32" ? "gda.exe" : "gda";
  const fallback = process.platform === "win32" ? "gda" : "gda.exe";
  const candidates = [path.join(root, "build", "debug", preferred), path.join(root, "build", "debug", fallback)];
  const resolved = candidate === undefined ? (candidates.find((item) => fs.existsSync(item)) ?? candidates[0] as string) : path.resolve(candidate);
  if (!fs.existsSync(resolved)) {
    throw new Error("CLI executable not found: " + resolved + " (build it, or pass --exe / set GDA_CLI_EXE)");
  }
  return resolved;
}

function loadCliContract(root: string): CliContractData {
  const cli = projectLocalCli(cliExecutable(root));
  let stdout = "";
  let stderr = "";
  let exitCode = 1;
  try {
    const result = Bun.spawnSync([cli.executable, "commands", "--format", "json"], {
      cwd: cli.cwd,
      stdout: "pipe",
      stderr: "pipe",
    });
    stdout = result.stdout.toString();
    stderr = result.stderr.toString();
    exitCode = result.exitCode;
  } finally {
    cli.cleanup();
  }
  if (exitCode !== 0) {
    throw new Error("gda commands --format json failed: " + stderr.trim());
  }
  const { data } = JSON.parse(stdout);
  if (data?.surface !== "composed" || !Array.isArray(data.aliases) || data.aliases.length ||
      !data.contract || !data.capabilities || !Object.keys(data.capabilities).length) {
    throw new Error("expected the native composed CLI contract and capabilities");
  }
  return { ...data.contract, capabilities: data.capabilities };
}

type Tree = Record<string, string>;

export interface Violation {
  file: string;
  line: number;
  rule: string;
  message: string;
  token?: string;
}

export interface Contract {
  commands: Set<string>;
  flags: Set<string>;
  globalFlags: Set<string>;
  localFlags: Map<string, Set<string>>;
  capabilities: Map<string, Capability>;
  envelopeKeys: Set<string>;
}

interface WhitelistEntry {
  file: string;
  rule: string;
  contains: string;
  reason: string;
}

const BOOKS = [
  "gda-bootstrap",
  "gda-command-composition",
  "gda-project-authoring",
  "gda-project-restructure",
  "gda-runtime-verification",
  "gda-safe-operations",
];

const MAX_FILE_TOKENS = 2000;
const MAX_TOTAL_TOKENS = 24000;
const MAX_FILE_CHARS = 4000;
const MAX_TOTAL_CHARS = 40000;

const BANNED: Array<{ rule: string; pattern: RegExp; message: string }> = [
  { rule: "version-pin", pattern: /\b0\.3\.1\b/g, message: "skills must not pin the retired 0.3.1 version" },
  { rule: "version-number", pattern: /(?<![\d.])\d+\.\d+\.\d+(?![\d.])/g, message: "skills must not contain a literal version; use a placeholder" },
  { rule: "version-lts-pin", pattern: /(?:(?<![\d.])\d+\.\d+(?!\.\d)(?![\d.])\s*LTS\b)/g, message: "skills must not pin a two-segment LTS version; verify the on-site version instead" },
  { rule: "retired-env-var", pattern: /\bGDA_PORT\b/g, message: "GDA_PORT is a retired environment variable; select the target explicitly" },
  { rule: "retired-env-var", pattern: /\bGDA_HOST\b/g, message: "GDA_HOST is a retired environment variable; select the target explicitly" },
  { rule: "git-ref-pin", pattern: /github:jesspig\/Game-Develop-Autopilot#[^\s"')]+/g, message: "skills must not pin a Git ref" },
  { rule: "bunx", pattern: /\bbunx\b/gi, message: "skills must not tell users to run bunx" },
  { rule: "port-9527", pattern: /\b9527\b/g, message: "the old fixed port 9527 must not appear" },
  { rule: "gda-serve", pattern: /\bgda\s+serve\b/gi, message: "gda serve was removed" },
  { rule: "gda-api", pattern: /\bgda\s+api\b/gi, message: "gda api was removed" },
  { rule: "allow-write", pattern: /Allow write/gi, message: "the Allow write checkbox was removed" },
  { rule: "authorization-gate", pattern: /authorization|GDA_ALLOW|auth_mode/gi, message: "the allow-list gate was replaced by confirm and side_effect/annotations" },
  { rule: "rest-api", pattern: /\bREST\b/g, message: "the REST face was removed" },
  { rule: "config-panel", pattern: /MCP Config dock|配置面板|控制面板|授权开关|allow-list|allow list/gi, message: "the config panel and allow-list are gone; use confirm and annotations" },
  { rule: "mcp", pattern: /\bMCP\b/gi, message: "MCP protocol content must not appear in CLI-only skills" },
  { rule: "mcp", pattern: /Model Context Protocol/gi, message: "Model Context Protocol must not be described in skills" },
  { rule: "mcp", pattern: /\bmcp_url\b/gi, message: "mcp_url is a retired MCP connection record" },
  { rule: "mcp", pattern: /\bmcpServers\b/g, message: "mcpServers is a retired MCP client configuration" },
  { rule: "mcp", pattern: /godot:\/\/skills/gi, message: "godot://skills is a retired MCP resource URI" },
  { rule: "mcp", pattern: /\bsearch_tools\b/gi, message: "search_tools is a retired MCP meta tool; use gda commands" },
  { rule: "mcp", pattern: /\bget_tool_detail\b/gi, message: "get_tool_detail is a retired MCP meta tool; use gda commands" },
  { rule: "mcp", pattern: /\bcall_tool\b/gi, message: "call_tool is a retired MCP meta tool; use gda call" },
  { rule: "mcp", pattern: /\blist_categories\b/gi, message: "list_categories is a retired MCP meta tool; use gda commands" },
  { rule: "mcp", pattern: /\bresources\/list\b/gi, message: "resources/list is a retired MCP resource method" },
  { rule: "mcp", pattern: /\bresources\/read\b/gi, message: "resources/read is a retired MCP resource method" },
  { rule: "mcp", pattern: /\bprompts\/list\b/gi, message: "prompts/list is a retired MCP prompt method" },
  { rule: "mcp", pattern: /\bprompts\/get\b/gi, message: "prompts/get is a retired MCP prompt method" },
  { rule: "mcp", pattern: /\btasks\/get\b/gi, message: "tasks/get is a retired MCP task method; use gda commands" },
  { rule: "mcp", pattern: /\btasks\/cancel\b/gi, message: "tasks/cancel is a retired MCP task method; use gda commands" },
  { rule: "mcp", pattern: /\bresultType\b/g, message: "resultType is a retired MCP task field" },
  { rule: "mcp", pattern: /\btaskId\b/g, message: "taskId is a retired MCP task field" },
  { rule: "mcp", pattern: /--direct\b/g, message: "--direct is a retired MCP-era flag; use gda call" },
  { rule: "mcp", pattern: /--transport\b/g, message: "--transport is a retired MCP-era flag; native IPC only" },
  { rule: "mcp", pattern: /--no-fallback\b/g, message: "--no-fallback is a retired MCP-era flag; no HTTP fallback exists" },
  { rule: "mcp", pattern: /--input\b/g, message: "--input is a retired MCP-era flag; use --confirm" },
  { rule: "mcp", pattern: /--async\b/g, message: "--async is a retired MCP-era flag; use gda commands" },
  { rule: "drift-count", pattern: /(?:\b\d+\s+(?:tools|aliases)\b|\d+\s*个?\s*(?:工具|别名))/gi, message: "discover capabilities instead of pinning counts" },
  { rule: "retired-option", pattern: /--(?:process|docs|logs|monitor|debugger|call-wait)\b/g, message: "discover supported options with gda --help" },
  { rule: "drift-version", pattern: /\b0\.[46]\.(?:x|0)\b/gi, message: "version windows are drift-prone; describe current behaviour instead of version history" },
];

const WHITELIST: WhitelistEntry[] = [];

export function collectTree(root: string): Tree {
  if (!fs.existsSync(root)) {
    throw new Error(`missing directory: ${root}`);
  }
  const files: Tree = {};
  const walk = (dir: string, prefix: string): void => {
    for (const entry of fs.readdirSync(dir, { withFileTypes: true }).sort((a, b) => a.name.localeCompare(b.name))) {
      const full = path.join(dir, entry.name);
      const relative = prefix === "" ? entry.name : `${prefix}/${entry.name}`;
      if (entry.isDirectory()) {
        walk(full, relative);
      } else if (entry.isFile()) {
        files[relative] = fs.readFileSync(full, "utf8").replace(/\r\n/g, "\n");
      }
    }
  };
  walk(root, "");
  return files;
}

export function readContract(root: string): Contract {
  const raw = loadCliContract(root);
  const commands = new Set(raw.commands);
  const globalFlags = new Set(raw.global_flags);
  const flags = new Set(globalFlags);
  const localFlags = new Map<string, Set<string>>();
  for (const [name, options] of Object.entries(raw.local_flags)) {
    localFlags.set(name, new Set(options));
    for (const flag of options) flags.add(flag);
  }
  const capabilities = new Map(Object.entries(raw.capabilities));
  for (const [verb, capability] of capabilities) {
    const local = localFlags.get(verb);
    if (!commands.has(verb) || !local?.size || local.size !== capability.flags.length ||
        capability.flags.some((flag) => !local.has(flag))) {
      throw new Error(`inconsistent command or local flags for ${verb}`);
    }
  }
  if (!globalFlags.size || !raw.envelope_keys.length) throw new Error("incomplete CLI contract");
  return { commands, flags, globalFlags, localFlags, capabilities, envelopeKeys: new Set(raw.envelope_keys) };
}

function lineOf(text: string, index: number): number {
  return text.slice(0, index).split("\n").length;
}

function isWhitelisted(file: string, rule: string, line: string): boolean {
  return WHITELIST.some(
    (entry) => entry.file === file && entry.rule === rule && line.includes(entry.contains),
  );
}

function checkKeywords(files: Tree, violations: Violation[]): void {
  for (const [file, content] of Object.entries(files)) {
    for (const lineInfo of content.split(/\r?\n/).entries()) {
      const line = lineInfo[1];
      for (const banned of BANNED) {
        banned.pattern.lastIndex = 0;
        let match: RegExpExecArray | null;
        while ((match = banned.pattern.exec(line)) !== null) {
          if (!isWhitelisted(file, banned.rule, line)) {
            violations.push({
              file,
              line: lineInfo[0] + 1,
              rule: banned.rule,
              message: banned.message,
              token: match[0],
            });
          }
        }
      }
    }
  }
}

function checkDriftTables(file: string, content: string, violations: Violation[]): void {
  const lines = content.split(/\r?\n/);
  for (let i = 0; i + 1 < lines.length; i += 1) {
    const header = lines[i];
    if (!/^\s*\|.*\|\s*$/.test(header) || !/^\s*\|[\s:\-|]+\|\s*$/.test(lines[i + 1])) {
      continue;
    }
    if (!/\b(?:alias|old|legacy|deprecated|canonical|migration|迁移|旧名)\b/i.test(header)) {
      continue;
    }
    violations.push({
      file,
      line: i + 1,
      rule: "drift-alias-table",
      message: "alias and canonical migration tables are drift-prone; use gda --help and gda commands",
    });
  }
}

function commandSpans(content: string): Array<{ text: string; line: number }> {
  const spans: Array<{ text: string; line: number }> = [];
  for (const match of content.matchAll(/`gda[ \t]+([^`\n]*)`/g)) {
    spans.push({ text: `gda ${match[1]}`, line: lineOf(content, match.index ?? 0) });
  }
  for (const match of content.matchAll(/(?:^|\n)[ \t]*gda[ \t]+([^\n`]*)/g)) {
    const text = `gda ${match[1]}`;
    if (!spans.some((span) => span.text === text && Math.abs(span.line - lineOf(content, (match.index ?? 0) + 1)) <= 1)) {
      spans.push({ text, line: lineOf(content, (match.index ?? 0) + 1) });
    }
  }
  return spans;
}

function resolveCommand(tokens: string[], contract: Contract) {
  const pair = tokens.slice(0, 2).join(" ");
  const name = contract.commands.has(pair) ? pair : tokens[0];
  if (!contract.commands.has(name)) return undefined;
  const path = name.replace(" ", ".");
  return { path, localFlags: contract.localFlags.get(path) ?? contract.localFlags.get(name) ?? new Set<string>() };
}

function checkInvocation(file: string, line: number, tokens: string[], contract: Contract, violations: Violation[], batch = false): void {
  const reject = (rule: string, message: string) => violations.push({ file, line, rule, message });
  const standalone = ["--version", "--help", "--batch"];
  let at = 0;
  while (!batch && at < tokens.length && contract.globalFlags.has(tokens[at].split("=")[0])) {
    const flag = tokens[at++];
    if (standalone.includes(flag)) break;
    if (!["--pretty", "--json", "--dry-run"].includes(flag) && !flag.includes("=")) at++;
  }
  const outer = !batch && standalone.includes(tokens[at - 1]);
  const help = !batch && tokens.at(-1) === "--help";
  const topic = help && tokens[at] && !tokens[at].startsWith("--") ? tokens[at] : undefined;
  const resolved = resolveCommand(tokens.slice(at), contract);
  const verb = topic ?? resolved?.path;
  const capability = verb ? contract.capabilities.get(verb) : undefined;
  if (!outer && !(help && !topic) && (!resolved || (batch && !capability))) {
    reject("unknown-command", `unknown command or help topic: ${tokens.join(" ")}`);
  }
  const local = resolved?.localFlags;
  const flags = tokens.filter((token) => token.startsWith("--")).map((token) => token.split("=")[0]);
  for (const flag of flags) {
    if (contract.globalFlags.has(flag)) {
      if (!batch && !(topic && flag === "--batch")) continue;
    } else if (help && !topic ? contract.flags.has(flag) : !outer && local?.has(flag)) {
      continue;
    }
    reject("unknown-flag", `${flag} is unavailable in ${tokens.join(" ")}`);
  }
  if (!capability || help || outer) return;
  const selected = (names: string[]) => names.filter((name) => flags.includes(`--${name}`));
  const refs = selected(capability.ref_dimensions);
  const members = selected(capability.members);
  const locator = capability.locator_overrides?.[refs[0]];
  const required = locator?.member_required ?? capability.member_required;
  const what = locator?.what ?? capability.what;
  const whatValues: string[] = [];
  for (let index = 0; index < tokens.length; index += 1) {
    if (tokens[index] === "--what" && index + 1 < tokens.length) whatValues.push(tokens[index + 1]);
    else if (tokens[index].startsWith("--what=")) whatValues.push(tokens[index].slice("--what=".length));
  }
  const badCategory = whatValues.some((value) => value === "" || !what?.includes(value));
  if (refs.length !== 1 || new Set(flags).size !== flags.length ||
      badCategory ||
      (locator?.target === "request_id" && members.length > 0) ||
      (flags.includes("--args") && flags.includes("--args-file")) ||
      members.length > 1 || (required && !members.length) ||
      (capability.value_required && !flags.includes("--value")) ||
      (capability.args_required && !flags.includes("--args") && !flags.includes("--args-file"))) {
    reject("invalid-composition", `check locator, member and arguments: ${tokens.join(" ")}`);
  }
  const confirmed = tokens.some((token, index) => {
    if (token === "--confirm") return true;
    if (!token.startsWith("--confirm=") || index === 0) return false;
    const value = token.slice("--confirm=".length).toLowerCase();
    return ["yes", "true", "1", "on"].includes(value);
  });
  if ((capability.confirm || capability.confirm_refs.includes(refs[0])) && !confirmed) {
    reject("missing-confirm", `${verb} requires confirmation for this step`);
  }
}

function checkCommands(file: string, content: string, contract: Contract, violations: Violation[]): void {
  for (const span of commandSpans(content)) {
    const tokens = span.text.trim().split(/\s+/).slice(1);
    checkInvocation(file, span.line, tokens, contract, violations);
  }
}

function checkFencedJson(file: string, content: string, contract: Contract, violations: Violation[]): void {
  for (const block of content.matchAll(/```(jsonl?)\r?\n([\s\S]*?)```/g)) {
    const batch = block[1] === "jsonl";
    const rows = batch ? block[2].trimEnd().split(/\r?\n/) : [block[2]];
    for (const [index, row] of rows.entries()) {
      const line = lineOf(content, block.index ?? 0) + 1 + index;
      let value: unknown;
      try {
        value = JSON.parse(row);
      } catch {
        violations.push({ file, line, rule: "json-parse", message: "invalid JSON" });
        continue;
      }
      if (batch) {
        if (!Array.isArray(value) || !value.length || !value.every((token) => typeof token === "string")) {
          violations.push({ file, line, rule: "batch-argv", message: "expected a non-empty JSON argv array" });
        } else {
          checkInvocation(file, line, value, contract, violations, true);
        }
      } else if (!value || typeof value !== "object" || Array.isArray(value)) {
        violations.push({ file, line, rule: "json-schema", message: "expected a CLI envelope" });
      } else {
        for (const key of Object.keys(value)) {
          if (!contract.envelopeKeys.has(key)) {
            violations.push({ file, line, rule: "json-key", message: `unknown CLI envelope field ${key}` });
          }
        }
      }
    }
  }
}

function checkBudgets(label: string, files: Tree, violations: Violation[]): void {
  let total = 0;
  let totalChars = 0;
  for (const [relative, content] of Object.entries(files)) {
    const tokens = content.split(/\s+/).filter((token) => token.length > 0).length;
    const chars = content.length;
    total += tokens;
    totalChars += chars;
    if (tokens > MAX_FILE_TOKENS) {
      violations.push({
        file: `${label}/${relative}`,
        line: 1,
        rule: "budget-file",
        message: `${tokens} load tokens exceed the per-file limit of ${MAX_FILE_TOKENS}`,
      });
    }
    if (chars > MAX_FILE_CHARS) {
      violations.push({
        file: `${label}/${relative}`,
        line: 1,
        rule: "budget-file-chars",
        message: `${chars} characters exceed the per-file character limit of ${MAX_FILE_CHARS}`,
      });
    }
  }
  if (total > MAX_TOTAL_TOKENS) {
    violations.push({
      file: label,
      line: 1,
      rule: "budget-total",
      message: `${total} load tokens exceed the total limit of ${MAX_TOTAL_TOKENS}`,
    });
  }
  if (totalChars > MAX_TOTAL_CHARS) {
    violations.push({
      file: label,
      line: 1,
      rule: "budget-total-chars",
      message: `${totalChars} characters exceed the total character limit of ${MAX_TOTAL_CHARS}`,
    });
  }
}

function checkEntryCard(file: string, content: string, violations: Violation[]): void {
  const required: Array<{ pattern: RegExp; message: string }> = [
    { pattern: /gda\s+--version\b/, message: "entry card must verify the CLI identity with gda --version" },
    { pattern: /gda\s+commands\s+--format\s+json\b/, message: "entry card must read the command contract" },
    { pattern: /surface\s*=\s*composed/, message: "entry card must require the composed command surface" },
    { pattern: /aliases\s*=\s*\[\]/, message: "entry card must require an empty alias set" },
    { pattern: /gda\s+driver\s+list\b/, message: "entry card must show backend discovery with gda driver list" },
    { pattern: /gda\s+driver\s+describe\b/, message: "entry card must describe the selected backend" },
    { pattern: /gda\s+driver\s+status\b/, message: "entry card must show backend status" },
    { pattern: /--backend\b/, message: "entry card must require explicit backend selection" },
    { pattern: /--args-file\b/, message: "entry card must show args-file handling" },
    { pattern: /--confirm\b/, message: "entry card must show the --confirm gate" },
    { pattern: /CONFIRMATION_REQUIRED\b/, message: "entry card must describe the CONFIRMATION_REQUIRED response" },
    { pattern: /request_sent\s*=\s*false/, message: "entry card must describe request_sent=false" },
    { pattern: /gda\s+get\s+--scene\s+--help\b/, message: "show verb-specific option help" },
    { pattern: /gda\s+--scene\s+--help\b/, message: "show standalone option help" },
    { pattern: /gda\s+--batch\b/, message: "show batch mode" },
    { pattern: /gda\s+watch\b/, message: "entry card must show the watch snapshot verb" },
    { pattern: /headless-first/i, message: "entry card must state the headless-first default" },
  ];
  for (const entry of required) {
    if (!entry.pattern.test(content)) {
      violations.push({ file, line: 1, rule: "entry-cli-only", message: entry.message });
    }
  }
  const routingRows = content.split(/\r?\n/).filter((line) => {
    if (!/^\s*\|/.test(line)) return false;
    return BOOKS.some((book) => book !== "gda-bootstrap" && line.includes(book));
  }).length;
  if (routingRows < 3) {
    violations.push({
      file,
      line: 1,
      rule: "entry-routing",
      message: "entry card must route first-level domains to domain skills in a table",
    });
  }
}

function markdownLinkTargets(content: string): Array<{ target: string; line: number }> {
  const targets: Array<{ target: string; line: number }> = [];
  for (const match of content.matchAll(/!?\[[^\]]*\]\(([^)]+)\)/g)) {
    let target = (match[1] ?? "").trim();
    if (target.startsWith("<")) {
      const end = target.indexOf(">");
      if (end >= 0) target = target.slice(0, end + 1);
    } else {
      target = target.split(/\s+/)[0] ?? "";
    }
    targets.push({ target, line: lineOf(content, match.index ?? 0) });
  }
  return targets;
}

function resolveRelativeLink(sourceRelative: string, rawTarget: string): string | null {
  let target = rawTarget.trim();
  if (target.startsWith("<") && target.endsWith(">")) target = target.slice(1, -1).trim();
  if (target === "" || target.startsWith("#")) return null;
  if (/^https?:\/\//i.test(target)) return null;
  if (/^[a-z][a-z0-9+.-]*:/i.test(target)) return null;
  if (target.includes("<") || target.includes(">")) return null;
  const targetPath = target.split("#")[0].split("?")[0];
  if (targetPath === "") return null;
  let decoded = targetPath;
  try {
    decoded = decodeURIComponent(targetPath);
  } catch {
    decoded = targetPath;
  }
  if (decoded.includes("<") || decoded.includes(">")) return null;
  const dir = sourceRelative.split("/").slice(0, -1).join("/");
  return path.posix.normalize(dir === "" ? decoded : path.posix.join(dir, decoded));
}

function checkRelativeLinks(label: string, files: Tree, violations: Violation[]): void {
  for (const [relative, content] of Object.entries(files)) {
    const parts = relative.split("/");
    const book = parts[0];
    if (book === undefined) continue;
    if (parts[1] === "assets") continue;
    for (const link of markdownLinkTargets(content)) {
      const resolved = resolveRelativeLink(relative, link.target);
      if (resolved === null) continue;
      const resolvedParts = resolved.split("/");
      const pointsToRefOrAsset = resolvedParts[1] === "references" || resolvedParts[1] === "assets";
      const mentionsRefOrAsset =
        resolvedParts.includes("references") ||
        resolvedParts.includes("assets") ||
        link.target.split("/").includes("references") ||
        link.target.split("/").includes("assets");
      if (!pointsToRefOrAsset && !mentionsRefOrAsset) continue;
      const fullName = `${label}/${relative}`;
      if (resolvedParts[0] !== book || !pointsToRefOrAsset) {
        violations.push({ file: fullName, line: link.line, rule: "broken-link", message: `link target ${link.target} does not stay inside ${book}/references or ${book}/assets` });
        continue;
      }
      if (files[resolved] === undefined) {
        violations.push({ file: fullName, line: link.line, rule: "broken-link", message: `link target ${link.target} does not exist (resolved ${resolved})` });
      }
    }
  }
}

function checkOrphanReferences(label: string, files: Tree, violations: Violation[]): void {
  for (const book of BOOKS) {
    const skillRelative = `${book}/SKILL.md`;
    const skill = files[skillRelative];
    if (skill === undefined) continue;
    const linked = new Set<string>();
    for (const link of markdownLinkTargets(skill)) {
      const resolved = resolveRelativeLink(skillRelative, link.target);
      if (resolved !== null) linked.add(resolved);
    }
    for (const relative of Object.keys(files)) {
      const parts = relative.split("/");
      if (parts[0] !== book || parts[1] !== "references") continue;
      if (!relative.endsWith(".md")) continue;
      if (!linked.has(relative)) {
        violations.push({ file: `${label}/${relative}`, line: 1, rule: "orphan-reference", message: `reference ${relative} is not linked from ${skillRelative}` });
      }
    }
  }
}

function checkTree(label: string, files: Tree, contract: Contract, violations: Violation[]): void {
  const roots = new Set<string>();
  for (const [relative, content] of Object.entries(files)) {
    const parts = relative.split("/");
    const book = parts[0];
    if (book === undefined || !BOOKS.includes(book)) {
      violations.push({ file: `${label}/${relative}`, line: 1, rule: "unknown-book", message: `unknown book ${book}` });
      continue;
    }
    roots.add(book);
    const isSkillDoc = parts.length === 2 && parts[1] === "SKILL.md";
    const isReference = parts.length >= 3 && parts[1] === "references" && parts[2] !== undefined && parts[parts.length - 1].endsWith(".md");
    const isAsset = parts.length >= 3 && parts[1] === "assets" && parts[2] !== undefined && parts[parts.length - 1].endsWith(".md");
    if (!isSkillDoc && !isReference && !isAsset) {
      violations.push({
        file: `${label}/${relative}`,
        line: 1,
        rule: "unexpected-file",
        message: "a book may only contain SKILL.md, references/*.md and assets/*.md",
      });
      continue;
    }
    if (isSkillDoc) {
      let frontmatter: { name: string; description: string } | null = null;
      try {
        frontmatter = parseFrontmatter(content, `${label}/${relative}`);
      } catch (error) {
        violations.push({
          file: `${label}/${relative}`,
          line: 1,
          rule: "frontmatter",
          message: error instanceof Error ? error.message : String(error),
        });
      }
      if (frontmatter !== null && frontmatter.name !== book) {
        violations.push({
          file: `${label}/${relative}`,
          line: 2,
          rule: "frontmatter",
          message: `name ${frontmatter.name} does not match directory ${book}`,
        });
      }
    }
    const fullName = `${label}/${relative}`;
    checkKeywords({ [fullName]: content }, violations);
    checkDriftTables(fullName, content, violations);
    checkCommands(fullName, content, contract, violations);
    checkFencedJson(fullName, content, contract, violations);
  }
  for (const book of BOOKS) {
    if (!roots.has(book)) {
      violations.push({ file: `${label}/${book}`, line: 1, rule: "missing-book", message: `missing book ${book}` });
    } else if (files[`${book}/SKILL.md`] === undefined) {
      violations.push({ file: `${label}/${book}`, line: 1, rule: "missing-skill", message: `missing ${book}/SKILL.md` });
    }
  }
  checkRelativeLinks(label, files, violations);
  checkOrphanReferences(label, files, violations);
  const card = files["gda-bootstrap/SKILL.md"];
  if (card !== undefined) {
    checkEntryCard(`${label}/gda-bootstrap/SKILL.md`, card, violations);
  }
  checkBudgets(label, files, violations);
}

function parseFrontmatter(content: string, label: string): { name: string; description: string } | null {
  if (content.startsWith("\uFEFF")) {
    throw new Error(`${label}: UTF-8 BOM is not allowed`);
  }
  const lines = content.split(/\r?\n/);
  if (lines[0] !== "---") {
    throw new Error(`${label}: first line must be ---`);
  }
  const end = lines.indexOf("---", 1);
  if (end === -1) {
    throw new Error(`${label}: frontmatter is not closed`);
  }
  const fields = new Map<string, string>();
  for (const line of lines.slice(1, end)) {
    if (line.trim() === "") {
      throw new Error(`${label}: blank line inside frontmatter`);
    }
    const separator = line.indexOf(":");
    if (separator === -1) {
      throw new Error(`${label}: frontmatter line has no key: ${line}`);
    }
    const key = line.slice(0, separator).trim();
    const value = line.slice(separator + 1).trim();
    if (fields.has(key)) {
      throw new Error(`${label}: duplicate frontmatter key ${key}`);
    }
    fields.set(key, value);
  }
  for (const key of fields.keys()) {
    if (key !== "name" && key !== "description") {
      throw new Error(`${label}: unexpected frontmatter key ${key}`);
    }
  }
  const name = fields.get("name");
  const description = fields.get("description");
  if (name === undefined || description === undefined) {
    throw new Error(`${label}: frontmatter needs name and description`);
  }
  if (!/^[a-z0-9]+(-[a-z0-9]+)*$/.test(name)) {
    throw new Error(`${label}: invalid skill name ${name}`);
  }
  if (!(description.startsWith("\"") && description.endsWith("\"")) || description.length < 3) {
    throw new Error(`${label}: description must be a non-empty double-quoted string`);
  }
  if (description.length > 1026) {
    throw new Error(`${label}: description exceeds 1024 characters`);
  }
  return { name, description };
}

export function checkAll(en: Tree, contract: Contract): Violation[] {
  const violations: Violation[] = [];
  checkTree("skills", en, contract, violations);
  return violations.sort((a, b) => `${a.file}:${a.line}:${a.rule}`.localeCompare(`${b.file}:${b.line}:${b.rule}`));
}

function sampleTree(overrides: Record<string, string>): Tree {
  const tree: Tree = {};
  for (const book of BOOKS) {
    tree[`${book}/SKILL.md`] = `---\nname: ${book}\ndescription: "sample"\n---\n\n# ${book}\n\ngda driver list\n`;
  }
  return { ...tree, ...overrides };
}

function runSelfTest(contract: Contract): void {
  const failures: string[] = [];
  const valid: Violation[] = [];
  for (const example of ["get --scene . --property name", "--backend godot get --scene .", "--backend=godot get --scene .",
    "get --runtime 1", "get --managed . --property Score --confirm",
    "get --managed . --property Score --confirm=true",
    "--dry-run get --scene . --property name",
    "driver describe godot", "get --scene --help", "--scene --help", "--batch --wait 5"]) {
    checkCommands("example", `gda ${example}`, contract, valid);
  }
  if (valid.length) failures.push(`valid examples rejected: ${JSON.stringify(valid)}`);
  for (const example of ["--backend godot get --method nope", "get --method --help", "driver unknown",
    "get --managed . --confirm", "get --managed . --property Score --confirm=false", "get --managed . --property Score --confirm=0",
    "list --managed . --what enums --confirm", "list --managed . --what=bogus --confirm", "get --runtime 1 --property name",
    "get --scene . --scene Child", "tree --scene . --args {} --args-file tree.json"]) {
    const invalid: Violation[] = [];
    checkCommands("example", `gda ${example}`, contract, invalid);
    if (!invalid.length) failures.push(`invalid example accepted: ${example}`);
  }
  const badReference = [
    "bunx 9527 gda serve gda api Allow write REST authorization MCP Config dock",
    "0.3.1",
    "MCP search_tools get_tool_detail call_tool mcp_url mcpServers godot://skills resources/list prompts/get tasks/get resultType taskId",
    "gda call --process retired",
    "gda get --scene . --singleton Engine",
    "gda list --resource res://example.tres",
    "```jsonl",
    "[42]",
    "```",
    "The catalog has 12 tools and 13 aliases, deprecated from 0.4.x to 0.6.x.",
    "| old | canonical |",
    "| --- | --- |",
    "| foo | bar |",
    "```json",
    "{\"mcp_url\": \"x\", \"wrong_field\": 1, \"action\": \"bogus_action\"}",
    "```",
    "```json",
    "{\"action\": ",
    "```",
    "gda nope --all --bogus-flag",
    "Blender 5.2 LTS with GDA_PORT and GDA_HOST",
  ].join("\n");
  const overrides: Record<string, string> = {
    "gda-bootstrap/SKILL.md": "---\nname: gda-bootstrap\ndescription: \"sample\"\n---\n\n# gda-bootstrap\n\n[missing](references/missing.md)\n",
    "gda-bootstrap/references/bad.md": badReference,
    "gda-bootstrap/references/orphan.md": "# orphan\n",
    "gda-bootstrap/references/huge.md": "x".repeat(45000),
    "gda-bootstrap/OTHER.md": "unexpected file in the book root",
    "gda-bootstrap-bad/SKILL.md": "---\nname: bad\ndescription: \"bad\"\n---\n\n# bad\n",
  };
  const en = sampleTree(overrides);
  const withoutCard = { ...en };
  delete withoutCard["gda-bootstrap/SKILL.md"];
  const violations = [
    ...checkAll(withoutCard, contract),
    ...checkAll(en, contract),
  ];
  const rules = new Set(violations.map((violation) => violation.rule));
  for (const expected of [
    "unknown-book", "bunx", "port-9527", "gda-serve", "gda-api", "allow-write",
    "authorization-gate", "config-panel", "rest-api", "version-pin",
    "version-number", "unknown-command", "unknown-flag", "unexpected-file",
    "missing-skill", "mcp", "drift-count", "drift-version", "drift-alias-table",
    "retired-option", "invalid-composition", "missing-confirm", "batch-argv", "json-key", "json-parse", "entry-cli-only",
    "entry-routing", "version-lts-pin", "retired-env-var", "broken-link",
    "orphan-reference", "budget-file-chars", "budget-total-chars",
  ]) {
    if (!rules.has(expected)) {
      failures.push(`self-test did not detect ${expected}`);
    }
  }
  const goodTree = sampleTree({
    "gda-bootstrap/SKILL.md": "---\nname: gda-bootstrap\ndescription: \"sample\"\n---\n\n# gda-bootstrap\n\n[good](references/good.md) [spaced](<references/good.md>) [web](https://example.invalid/references/nope.md) [anchor](#references/nope.md) [placeholder](references/<name>.md)\n",
    "gda-bootstrap/references/good.md": "# good\n",
    "gda-bootstrap/assets/template.md": "# template\n\n[placeholder](references/missing-in-template.md)\n",
  });
  const goodRules = new Set(checkAll(goodTree, contract).map((violation) => violation.rule));
  if (goodRules.has("broken-link") || goodRules.has("orphan-reference")) {
    failures.push("self-test good-link sample produced broken-link or orphan-reference");
  }
  if (goodRules.has("budget-file-chars") || goodRules.has("budget-total-chars")) {
    failures.push("self-test good-link sample produced a character-budget violation");
  }
  if (failures.length > 0) {
    for (const failure of failures) {
      process.stderr.write(`${failure}\n`);
    }
    process.exit(1);
  }
  process.stdout.write(`skills-guard self-test OK (${violations.length} sample violations detected)\n`);
}

function main(): void {
  const rootArg = process.argv.indexOf("--root");
  const root = rootArg === -1 ? process.cwd() : path.resolve(process.argv[rootArg + 1] ?? ".");
  const contract = readContract(root);
  if (process.argv.includes("--self-test")) {
    runSelfTest(contract);
    return;
  }
  const en = collectTree(path.join(root, "skills"));
  const violations = checkAll(en, contract);
  if (violations.length > 0) {
    for (const violation of violations) {
      process.stderr.write(`${violation.file}:${violation.line}: [${violation.rule}] ${violation.message}\n`);
    }
    process.stderr.write(`skills-guard FAILED with ${violations.length} violation(s)\n`);
    process.exit(1);
  }
  process.stdout.write(`skills-guard OK (${Object.keys(en).length} files)\n`);
}

if (import.meta.main) {
  main();
}