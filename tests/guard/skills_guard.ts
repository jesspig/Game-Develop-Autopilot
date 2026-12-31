import fs from "node:fs";
import path from "node:path";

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
  capabilities: Map<string, Set<string>>;
  envelopeKeys: Set<string>;
  legacyCommands: Set<string>;
  legacyOptions: Set<string>;
}

const STATIC_COMMANDS = ["discover", "commands"];
const GLOBAL_FLAGS = ["--help", "--version", "--pretty", "--json", "--format", "--backend", "--instance",
  "--dry-run", "--fields", "--timeout"];
const DISCOVER_FLAGS = ["--action", "--instances", "--prune-stale", "--format", "--backend", "--instance",
  "--help", "--pretty", "--json"];
const ACTION_FLAGS = ["--args", "--args-file", "--confirm", "--as", "--backend", "--instance",
  "--format", "--help", "--pretty", "--json", "--dry-run", "--fields", "--timeout"];
const ENVELOPE_KEYS = ["schema_version", "ok", "command", "data", "error", "meta", "warnings"];
const LEGACY_COMMANDS = ["get", "set", "list", "call", "signal", "watch", "file", "exec",
  "tree", "resource", "txn", "create", "delete", "save", "driver", "task", "log", "test"];
const LEGACY_OPTIONS = ["--scene", "--property", "--resource", "--managed", "--what", "--verb", "--dimension",
  "--singleton", "--object-id", "--group", "--memory", "--class", "--method", "--value", "--type-hint",
  "--signal", "--process", "--docs", "--logs", "--monitor", "--debugger", "--call-wait", "--project", "--id",
  "--socket", "--direct", "--transport", "--no-fallback", "--input", "--async", "--batch"];

export function readContract(_root: string): Contract {
  const localFlags = new Map<string, Set<string>>();
  localFlags.set("discover", new Set(DISCOVER_FLAGS));
  localFlags.set("commands", new Set(["--format", "--json", "--help", "--pretty"]));
  const flags = new Set([...GLOBAL_FLAGS, ...DISCOVER_FLAGS, ...ACTION_FLAGS]);
  return {
    commands: new Set(STATIC_COMMANDS),
    flags,
    globalFlags: new Set(GLOBAL_FLAGS),
    localFlags,
    capabilities: new Map([["discover", new Set(DISCOVER_FLAGS)], ["commands", new Set(["--format"])]]),
    envelopeKeys: new Set(ENVELOPE_KEYS),
    legacyCommands: new Set(LEGACY_COMMANDS),
    legacyOptions: new Set(LEGACY_OPTIONS),
  };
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
  { rule: "mcp", pattern: /\bsearch_tools\b/gi, message: "search_tools is a retired MCP meta tool; discover with gda discover" },
  { rule: "mcp", pattern: /\bget_tool_detail\b/gi, message: "get_tool_detail is a retired MCP meta tool; discover with gda discover" },
  { rule: "mcp", pattern: /\bcall_tool\b/gi, message: "call_tool is a retired MCP meta tool; invoke with the generic action protocol" },
  { rule: "mcp", pattern: /\blist_categories\b/gi, message: "list_categories is a retired MCP meta tool; discover with gda discover" },
  { rule: "mcp", pattern: /\bresources\/list\b/gi, message: "resources/list is a retired MCP resource method" },
  { rule: "mcp", pattern: /\bresources\/read\b/gi, message: "resources/read is a retired MCP resource method" },
  { rule: "mcp", pattern: /\bprompts\/list\b/gi, message: "prompts/list is a retired MCP prompt method" },
  { rule: "mcp", pattern: /\bprompts\/get\b/gi, message: "prompts/get is a retired MCP prompt method" },
  { rule: "mcp", pattern: /\btasks\/get\b/gi, message: "tasks/get is a retired MCP task method; discover with gda discover" },
  { rule: "mcp", pattern: /\btasks\/cancel\b/gi, message: "tasks/cancel is a retired MCP task method; discover with gda discover" },
  { rule: "mcp", pattern: /\bresultType\b/g, message: "resultType is a retired MCP task field" },
  { rule: "mcp", pattern: /\btaskId\b/g, message: "taskId is a retired MCP task field" },
  { rule: "mcp", pattern: /--direct\b/g, message: "--direct is a retired MCP-era flag; use the generic action protocol" },
  { rule: "mcp", pattern: /--transport\b/g, message: "--transport is a retired MCP-era flag; native IPC only" },
  { rule: "mcp", pattern: /--no-fallback\b/g, message: "--no-fallback is a retired MCP-era flag; no HTTP fallback exists" },
  { rule: "mcp", pattern: /--input\b/g, message: "--input is a retired MCP-era flag; use --confirm" },
  { rule: "mcp", pattern: /--async\b/g, message: "--async is a retired MCP-era flag; discover with gda discover" },
  { rule: "legacy-verb", pattern: /\bgda\s+(?:get|set|list|call|signal|watch|file|exec|tree|resource|txn|create|delete|save|driver|task|log|test)\b/g, message: "legacy subcommand was retired; discover catalog actions with gda discover --format json" },
  { rule: "legacy-option", pattern: /--(?:scene|property|resource|managed|what|verb|dimension|singleton|object-id|group|memory|class|method|value|type-hint|signal|process|docs|logs|monitor|debugger|call-wait|project|id|socket)\b/g, message: "legacy locator or member option was retired; bind catalog dimensions from input_schema" },
  { rule: "drift-count", pattern: /(?:\b\d+\s+(?:tools|aliases|actions|dimensions)\b|\d+\s*个?\s*(?:工具|别名|动作|维度))/gi, message: "discover capabilities instead of pinning counts" },
  { rule: "drift-version", pattern: /\b0\.[46]\.(?:x|0)\b/gi, message: "version windows are drift-prone; describe current behaviour instead of version history" },
  { rule: "single-engine-root", pattern: /从当前目录上溯含 `project\.godot` 的工程根/g, message: "skill entry cards must recognize both Godot and Unity project roots" },
];

const WHITELIST: Array<{ file: string; rule: string; contains: string; reason: string }> = [];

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
          if (banned.rule === "version-number" && match[0] === "127.0.0.1") continue;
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
      message: "alias and canonical migration tables are drift-prone; use gda --help and gda discover --format json",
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

function checkInvocation(file: string, line: number, tokens: string[], contract: Contract, violations: Violation[], batch = false): void {
  const reject = (rule: string, message: string) => violations.push({ file, line, rule, message });
  if (!tokens.length) {
    reject("unknown-command", "empty gda invocation");
    return;
  }
  const flags = tokens.filter((token) => token.startsWith("--")).map((token) => token.split("=")[0]);
  for (const flag of flags) {
    if (contract.legacyOptions.has(flag)) {
      reject("unknown-flag", `${flag} is a retired locator or member option`);
    }
  }
  if (!batch && tokens.some((token) => token === "--help" || token === "--version") &&
      tokens.every((token) => token.startsWith("--"))) return;
  const head = tokens[0] as string;
  if (contract.legacyCommands.has(head)) {
    reject("unknown-command", `${head} is a retired composed subcommand; discover actions with gda discover --format json`);
    return;
  }
  const raw = flags.map((flag) => flag.toLowerCase());
  const confirmed = tokens.some((token, index) => {
    if (token === "--confirm") return true;
    if (!token.startsWith("--confirm=") || index === 0) return false;
    const value = token.slice("--confirm=".length).toLowerCase();
    return ["yes", "true", "1", "on"].includes(value);
  });
  if (tokens.some((token) => token.startsWith("--confirm=")) && !confirmed) {
    reject("invalid-composition", `--confirm cannot be disabled: ${tokens.join(" ")}`);
  }
  if (new Set(raw).size !== raw.length) {
    reject("invalid-composition", `duplicate flag in: ${tokens.join(" ")}`);
  }
  if (flags.includes("--args") && flags.includes("--args-file")) {
    reject("invalid-composition", `--args and --args-file are mutually exclusive: ${tokens.join(" ")}`);
  }
  if (contract.commands.has(head)) {
    const allowed = contract.localFlags.get(head) ?? new Set<string>();
    for (const flag of flags) {
      if (!allowed.has(flag) && !contract.globalFlags.has(flag)) {
        reject("unknown-flag", `${flag} is unavailable in ${tokens.join(" ")}`);
      }
    }
    if (head === "discover" && flags.includes("--action") && flags.includes("--instances")) {
      reject("invalid-composition", "discover --action and --instances are mutually exclusive");
    }
    if (head === "commands" && !flags.includes("--format") && !flags.includes("--help")) {
      reject("invalid-composition", "commands requires --format json");
    }
    return;
  }
  if (!/^(?:<action>|[a-z][a-z0-9_-]*)$/.test(head)) {
    reject("unknown-command", `unknown action or help topic: ${tokens.join(" ")}`);
    return;
  }
  const help = !batch && flags.includes("--help");
  const allowed = new Set(ACTION_FLAGS);
  for (const flag of flags) {
    if (!allowed.has(flag) && !/^--(?:<dimension>|[a-z][a-z0-9-]*)$/.test(flag)) {
      reject("unknown-flag", `${flag} is unavailable in ${tokens.join(" ")}`);
    }
  }
  if (help) return;
  if (!batch && (!flags.includes("--backend") || !flags.includes("--instance"))) {
    reject("missing-target", `select backend and instance explicitly: ${tokens.join(" ")}`);
  }
  if (!confirmed) {
    reject("missing-confirm", `catalog action requires confirmation review: ${tokens.join(" ")}`);
  }
  const dimensions = flags.filter((flag) => !allowed.has(flag));
  if (!dimensions.length && !flags.includes("--args") && !flags.includes("--args-file")) {
    reject("invalid-composition", `bind catalog dimensions or --args: ${tokens.join(" ")}`);
  }
  for (const flag of ["--backend", "--instance", "--format", "--fields", "--timeout", "--args", "--args-file", "--as"]) {
    const at = tokens.indexOf(flag);
    if (at >= 0 && !tokens.some((token) => token.startsWith(flag + "=")) &&
        (at + 1 >= tokens.length || tokens[at + 1].startsWith("--"))) {
      reject("invalid-composition", `missing value for ${flag}: ${tokens.join(" ")}`);
    }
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
    { pattern: /gda\s+--help\b/, message: "entry card must show the top-level help" },
    { pattern: /gda\s+discover\s+--help\b/, message: "entry card must show progressive discovery help" },
    { pattern: /gda\s+discover\s+--format\s+json\b/, message: "entry card must read the current action catalog" },
    { pattern: /gda\s+commands\s+--format\s+json\b/, message: "entry card must show the catalog root alias" },
    { pattern: /cli_version/, message: "entry card must check cli_version on the catalog root" },
    { pattern: /capabilities\.get/, message: "entry card must describe capabilities.get discovery" },
    { pattern: /program\.run/, message: "entry card must describe program.run invocation" },
    { pattern: /gda\s+discover\s+--instances\b/, message: "entry card must show loopback instance inspection" },
    { pattern: /gda\s+discover\s+--prune-stale\b/, message: "entry card must show explicit stale instance pruning" },
    { pattern: /\.gda\/instances/, message: "entry card must name the .gda/instances registry" },
    { pattern: /127\.0\.0\.1|::1/, message: "entry card must require loopback-only registration" },
    { pattern: /--backend\b/, message: "entry card must require explicit backend selection" },
    { pattern: /--instance\b/, message: "entry card must require explicit instance selection" },
    { pattern: /gda\s+discover\s+--action\b|gda\s+<action>\s+--help/, message: "entry card must show catalog-driven action help" },
    { pattern: /input_schema/, message: "entry card must require input_schema binding" },
    { pattern: /--confirm\b/, message: "entry card must show the --confirm gate" },
    { pattern: /CONFIRMATION_REQUIRED\b|exit\s*4\b/, message: "entry card must describe the confirmation gate" },
    { pattern: /request_sent\s*=\s*false|error_code/, message: "entry card must describe the error envelope" },
    { pattern: /脱敏|sanitize/, message: "entry card must state default redaction" },
    { pattern: /0\s*\/\s*1\s*\/\s*2\s*\/\s*3\s*\/\s*4\s*\/\s*130/, message: "entry card must state the six exit states" },
    { pattern: /21|22|23|24/, message: "entry card must describe catalog mismatch error codes" },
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
    tree[`${book}/SKILL.md`] = `---\nname: ${book}\ndescription: "sample"\n---\n\n# ${book}\n\ngda discover --help\n`;
  }
  return { ...tree, ...overrides };
}

function runSelfTest(contract: Contract): void {
  const failures: string[] = [];
  const valid: Violation[] = [];
  for (const example of [
    "--help", "--version", "discover", "discover --help", "discover --instances",
    "discover --prune-stale", "discover --format json --backend NAME --instance ID",
    "commands --format json", "discover --action NAME --backend NAME --instance ID",
    "sample --help", "--help --pretty",
    "sample --backend NAME --instance ID --target VALUE --args {} --confirm",
    "sample --backend=NAME --instance=ID --target VALUE --confirm --as ALIAS",
    "sample --backend NAME --instance ID --target VALUE --confirm=true --dry-run",
  ]) {
    checkCommands("example", `gda ${example}`, contract, valid);
  }
  if (valid.length) failures.push(`valid examples rejected: ${JSON.stringify(valid)}`);
  for (const example of [
    "get --scene . --property name", "set --backend NAME --instance ID --scene . --confirm",
    "list --format json", "call --backend NAME --instance ID --confirm",
    "driver list", "commands --json", "discover --scene .",
    "sample --backend NAME --instance ID --target VALUE",
    "sample --backend NAME --instance ID --target VALUE --confirm=false",
    "sample --backend NAME --instance ID --target VALUE --confirm=0",
    "sample --backend NAME --target VALUE --confirm",
    "sample --instance ID --target VALUE --confirm",
    "sample --backend NAME --instance ID --scene . --confirm",
    "sample --backend NAME --instance ID --args {} --args-file a.json --confirm",
    "sample --backend NAME --instance ID --target VALUE --confirm --confirm",
  ]) {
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
    "gda sample --backend NAME --instance ID --target VALUE",
    "gda sample --target VALUE --confirm",
    "gda sample --backend NAME --instance ID --args {} --args-file x.json --confirm",
    "Blender 5.2 LTS with GDA_PORT and GDA_HOST",
    "从当前目录上溯含 `project.godot` 的工程根",
  ].join("\n");
  const overrides: Record<string, string> = {
    "gda-bootstrap/SKILL.md": `---\nname: gda-bootstrap\ndescription: "sample"\n---\n\n# gda-bootstrap\n\n[missing](references/missing.md)\n`,
    "gda-bootstrap/references/bad.md": badReference,
    "gda-bootstrap/references/orphan.md": "# orphan\n",
    "gda-bootstrap/references/huge.md": "x".repeat(45000),
    "gda-bootstrap/OTHER.md": "unexpected file in the book root",
    "gda-bootstrap-bad/SKILL.md": `---\nname: bad\ndescription: "bad"\n---\n\n# bad\n`,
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
    "legacy-verb", "legacy-option", "invalid-composition", "missing-confirm", "missing-target",
    "batch-argv", "json-key", "json-parse", "entry-cli-only",
    "entry-routing", "version-lts-pin", "retired-env-var", "broken-link",
    "orphan-reference", "budget-file-chars", "budget-total-chars", "single-engine-root",
  ]) {
    if (!rules.has(expected)) {
      failures.push(`self-test did not detect ${expected}`);
    }
  }
  const goodTree = sampleTree({
    "gda-bootstrap/SKILL.md": `---\nname: gda-bootstrap\ndescription: "sample"\n---\n\n# gda-bootstrap\n\n[good](references/good.md) [spaced](<references/good.md>) [web](https://example.invalid/references/nope.md) [anchor](#references/nope.md) [placeholder](references/<name>.md)\n`,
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
