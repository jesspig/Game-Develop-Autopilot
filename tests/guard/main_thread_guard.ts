import path from "node:path";

import {
  ROOT,
  decodeUtf8Strict,
  escapeRegExp,
  isDirectory,
  readBytes,
  relativeWithin,
  toPosix,
  walkFiles,
} from "./guard_support";

const SCAN_DIR = path.join(ROOT, "src");
const SNIPPET_MAX = 120;
const RAW_START = /(?:u8|u|U|L)?R"([^()\s\\]{0,16})\(/y;

const CTX_MAIN = "main";
const CTX_MANAGED = "managed";
const CTX_FOREIGN = "foreign";

type Context = typeof CTX_MAIN | typeof CTX_MANAGED | typeof CTX_FOREIGN;

const THREAD_CONTEXT_RULES: ReadonlyArray<readonly [string, Context, string]> = [
  ["src/core/command_queue.hpp", CTX_FOREIGN, "队列任务体可在 transport 线程构造，只有 drain 后才在主线程执行。"],
  ["src/core/config.hpp", CTX_FOREIGN, "由 transport 线程直接包含。"],
  ["src/core/observability/thread_guard_fixture.cpp", CTX_FOREIGN, "守卫自测虚拟文件，不对应仓库源码。"],
  ["src/core/observability/sanitize_policy.cpp", CTX_FOREIGN, "transport 线程读取脱敏开关。"],
  ["src/core/observability/sanitize_policy.hpp", CTX_FOREIGN, "transport 线程读取脱敏开关。"],
  ["src/core/server_context.cpp", CTX_FOREIGN, "native control plane 绑定与端口解析发生在 transport 线程。"],
  ["src/core/server_context.hpp", CTX_FOREIGN, "native control plane 绑定与端口解析发生在 transport 线程。"],
  ["src/composition/engine.[ch]pp", CTX_MAIN, "组合执行器在编辑器主线程调用引擎。"],
  ["src/composition/lifecycle.[ch]pp", CTX_MAIN, "组合执行器在编辑器主线程调用引擎。"],
  ["src/composition/reflection.[ch]pp", CTX_MAIN, "组合执行器在编辑器主线程调用引擎。"],
  ["src/composition/scripting.[ch]pp", CTX_MAIN, "组合执行器在编辑器主线程调用引擎。"],
  ["src/composition/runtime.cpp", CTX_MAIN, "在编辑器主线程向游戏调试会话发起请求。"],
  ["src/composition/managed.[ch]pp", CTX_MAIN, "编辑器主线程执行组合操作与调试器回调。"],
  ["src/runtime/runtime_ops.[ch]pp", CTX_MAIN, "编辑器主线程执行组合操作与调试器回调。"],
  ["src/runtime/debugger_access.[ch]pp", CTX_MAIN, "编辑器主线程执行组合操作与调试器回调。"],
  ["src/runtime/*", CTX_MANAGED, "游戏进程侧：Godot 调用经 SceneTreeTimer 与 awaiter 排到游戏主线程。"],
  ["src/main.cpp", CTX_MAIN, "引擎插件生命周期回调（_enter_tree/_process/_exit_tree）由引擎在主线程驱动。"],
  ["src/core/editor_coords.cpp", CTX_MAIN, "纯几何换算，不触碰引擎状态。"],
  ["src/core/editor_coords.hpp", CTX_MAIN, "纯几何换算，不触碰引擎状态。"],
  ["src/core/editor_readiness.cpp", CTX_MAIN, "编辑器就绪探测只在主线程查询 EditorInterface。"],
  ["src/core/editor_readiness.hpp", CTX_MAIN, "编辑器就绪探测只在主线程查询 EditorInterface。"],
  ["src/core/export_guard.cpp", CTX_MAIN, "导出回调由引擎导出流程在主线程触发。"],
  ["src/core/export_guard.hpp", CTX_MAIN, "导出回调由引擎导出流程在主线程触发。"],
  ["src/core/mode_detector.cpp", CTX_MAIN, "运行模式探测在主线程读取引擎单例。"],
  ["src/core/mode_detector.hpp", CTX_MAIN, "运行模式探测在主线程读取引擎单例。"],
  ["src/core/observability/game_monitor.cpp", CTX_MAIN, "逐帧采样由游戏进程 SceneTree 的 process_frame 回调在主线程驱动。"],
  ["src/core/observability/game_monitor.hpp", CTX_MAIN, "逐帧采样状态只在游戏主线程读写。"],
  ["src/core/plugin_config.cpp", CTX_MAIN, "配置读写由主线程触发：配置面板、启动快照与组合操作的授权判定。"],
  ["src/core/plugin_config.hpp", CTX_MAIN, "配置读写由主线程触发：配置面板、启动快照与组合操作的授权判定。"],
  ["src/core/resource_registry.cpp", CTX_MAIN, "资源注册表只被主线程上的资源操作使用。"],
  ["src/core/resource_registry.hpp", CTX_MAIN, "资源注册表只被主线程上的资源操作使用。"],
  ["src/core/scene_dirty_tracker.cpp", CTX_MAIN, "脏场景标记由主线程的 _get_unsaved_status 与主线程工具读写。"],
  ["src/core/scene_dirty_tracker.hpp", CTX_MAIN, "脏场景标记由主线程的 _get_unsaved_status 与主线程工具读写。"],
  ["src/runtime/debugger_ops.cpp", CTX_MAIN, "调试器插件由编辑器在主线程回调。"],
  ["src/runtime/debugger_ops.hpp", CTX_MAIN, "调试器插件由编辑器在主线程回调。"],
  ["src/prompts/*", CTX_MAIN, "prompt 构造体经 CommandQueue 提交到主线程执行。"],
  ["src/resources/*", CTX_MAIN, "资源读取体经 CommandQueue 主线程预算提交执行。"],
  ["src/ui/*", CTX_MAIN, "编辑器 UI 控件只在主线程构造与回调。"],
  ["src/util/*", CTX_MAIN, "工具层纯转换与文件辅助，只被主线程上的 handler 调用。"],
];

const FOREIGN_MAIN_THREAD_SCOPES: ReadonlyMap<string, ReadonlySet<string>> = new Map([
  [
    "src/core/observability/thread_guard_fixture.cpp",
    new Set([
      "game_develop_autopilot::ThreadGuardFixture::exempt_call",
      "game_develop_autopilot::ThreadGuardFixture::exempt_multiline",
    ]),
  ],
]);

const GODOT_API_PATTERNS: ReadonlyArray<readonly [string, string]> = [
  ["godot::", "\\bgodot::[A-Za-z_]\\w*"],
  ["using namespace godot", "\\b(?:Engine|OS|FileAccess|DirAccess|ResourceLoader|ResourceSaver|SceneTree|Input|Time|DisplayServer|TranslationServer|ProjectSettings|ClassDB|GDScript|TCPServer|StreamPeerTCP|JSON|RegEx|PackedScene|Node|Control|RefCounted|Object|String|StringName|NodePath|Callable|Signal|Variant|Array|Dictionary)::[A-Za-z_]\\w*"],
];

const USING_NAMESPACE_GODOT = /\busing\s+namespace\s+godot\s*;/;

const CROSS_FILE_EXEMPTIONS: ReadonlyArray<readonly [RegExp, string]> = [
  [/^(?:game_develop_autopilot::)?util::/, "util 为纯数据转换，跨文件调用不直接触碰引擎状态"],
];

const CONTROL_KEYWORDS = new Set([
  "if",
  "for",
  "while",
  "switch",
  "catch",
  "do",
  "else",
  "return",
  "throw",
  "sizeof",
  "decltype",
  "new",
  "delete",
  "case",
  "default",
  "co_await",
  "co_return",
  "co_yield",
  "alignof",
  "static_assert",
  "noexcept",
]);

const DEFINITION_SUFFIXES = ["{", "const", "noexcept", "override", "final", "->", ":"];
const EMPTY_SCOPES: ReadonlySet<string> = new Set<string>();

interface Scope {
  kind: string;
  name: string | null;
  qualified: string;
  parent: Scope | null;
  start: number;
  end: number;
}

type Violation = [string, number, string, string, string];

function matchRawStart(text: string, index: number): RegExpExecArray | null {
  RAW_START.lastIndex = index;
  return RAW_START.exec(text);
}

function blank(chunk: string): string {
  return chunk.replace(/[^\n]/g, " ");
}

function maskCommentsAndLiterals(text: string): string {
  const out: string[] = [];
  const n = text.length;
  let index = 0;
  while (index < n) {
    const ch = text[index];
    if (ch === "/" && index + 1 < n && text[index + 1] === "/") {
      let end = text.indexOf("\n", index);
      if (end === -1) end = n;
      out.push(blank(text.slice(index, end)));
      index = end;
      continue;
    }
    if (ch === "/" && index + 1 < n && text[index + 1] === "*") {
      let end = text.indexOf("*/", index + 2);
      end = end === -1 ? n : end + 2;
      out.push(blank(text.slice(index, end)));
      index = end;
      continue;
    }
    if (ch === "R" || ch === "U" || ch === "L" || ch === "u") {
      const match = matchRawStart(text, index);
      if (match !== null) {
        const closer = ")" + match[1] + '"';
        let end = text.indexOf(closer, match.index + match[0].length);
        end = end === -1 ? n : end + closer.length;
        out.push(blank(text.slice(index, end)));
        index = end;
        continue;
      }
    }
    if (ch === '"' || ch === "'") {
      const quote = ch;
      let next = index + 1;
      while (next < n) {
        const current = text[next];
        if (current === "\\") {
          next += 2;
          continue;
        }
        if (current === quote) {
          next += 1;
          break;
        }
        if (current === "\n") {
          next += 1;
          break;
        }
        next += 1;
      }
      out.push(blank(text.slice(index, next)));
      index = next;
      continue;
    }
    out.push(ch);
    index += 1;
  }
  return out.join("");
}

function matchParen(text: string, openIndex: number): number {
  let depth = 0;
  let index = openIndex;
  while (index < text.length) {
    const ch = text[index];
    if (ch === "(") depth += 1;
    else if (ch === ")") {
      depth -= 1;
      if (depth === 0) return index;
    }
    index += 1;
  }
  return -1;
}

function definitionName(
  pending: string,
  pendingStart: number,
  fullText: string,
): [string | null, string | null] {
  const text = pending.trim();
  if (text === "") return [null, null];
  const lead = pending.length - pending.trimStart().length;

  const namespaceMatch = /\bnamespace\s+([A-Za-z_]\w*(?:::[A-Za-z_]\w*)*)/.exec(text);
  if (namespaceMatch !== null) return ["namespace", namespaceMatch[1]];

  const classMatch = /\b(?:class|struct)\s+([A-Za-z_][A-Za-z0-9_]*)/.exec(text);
  if (classMatch !== null) return ["class", classMatch[1]];

  const enumMatch = /\benum\s+(?:class\s+)?([A-Za-z_][A-Za-z0-9_]*)/.exec(text);
  if (enumMatch !== null) return ["class", enumMatch[1]];

  const functionPattern = /([A-Za-z_][A-Za-z0-9_]*(?:::[A-Za-z_~][A-Za-z0-9_]*)*)\s*\(/g;
  for (const match of text.matchAll(functionPattern)) {
    const name = match[1];
    const simple = name.split("::").at(-1) ?? name;
    if (CONTROL_KEYWORDS.has(simple)) continue;
    const localIndex = match.index ?? 0;
    const openIndex = pendingStart + lead + localIndex + match[0].length - 1;
    const closeIndex = matchParen(fullText, openIndex);
    if (closeIndex < 0) continue;
    const tail = fullText.slice(closeIndex + 1).trimStart();
    if (!DEFINITION_SUFFIXES.some((suffix) => tail.startsWith(suffix))) continue;
    const before = text.slice(0, localIndex).trimEnd();
    if (before.endsWith(".") || before.endsWith("->")) continue;
    if (before.includes("=")) continue;
    return ["function", name];
  }
  return [null, null];
}

function namespacePrefix(stack: Scope[]): string {
  for (let index = stack.length - 1; index >= 0; index -= 1) {
    if (stack[index].kind === "namespace") return stack[index].qualified;
  }
  return "";
}

function buildScopes(text: string): Scope[] {
  const scopes: Scope[] = [];
  const stack: Scope[] = [];
  let pending: string[] = [];
  let pendingStart = 0;
  const n = text.length;
  let index = 0;
  while (index < n) {
    const ch = text[index];
    if (ch === "{") {
      const [rawKind, name] = definitionName(pending.join(""), pendingStart, text);
      const parent = stack.length > 0 ? stack[stack.length - 1] : null;
      let kind = "block";
      let qualified = parent !== null ? parent.qualified : "";
      if (rawKind === "namespace" || rawKind === "class") {
        kind = rawKind;
        const prefix = namespacePrefix(stack);
        qualified = prefix !== "" ? `${prefix}::${name ?? ""}` : name ?? "";
      } else if (rawKind === "function") {
        kind = "function";
        const prefix = namespacePrefix(stack);
        let defName = name ?? "";
        if (!defName.includes("::") && parent !== null && parent.kind === "class") {
          defName = `${parent.name ?? ""}::${defName}`;
        }
        if (prefix !== "" && defName.startsWith(`${prefix}::`)) {
          qualified = defName;
        } else {
          qualified = prefix !== "" ? `${prefix}::${defName}` : defName;
        }
      }
      const scope: Scope = {
        kind,
        name: kind === "block" ? null : name,
        qualified,
        parent,
        start: index,
        end: n,
      };
      scopes.push(scope);
      stack.push(scope);
      pending = [];
      pendingStart = index + 1;
      index += 1;
      continue;
    }
    if (ch === "}") {
      if (stack.length > 0) {
        stack[stack.length - 1].end = index;
        stack.pop();
      }
      pending = [];
      pendingStart = index + 1;
      index += 1;
      continue;
    }
    if (ch === ";") {
      pending = [];
      pendingStart = index + 1;
      index += 1;
      continue;
    }
    if (pending.length === 0) pendingStart = index;
    pending.push(ch);
    index += 1;
  }
  return scopes;
}

function chainAt(scopes: Scope[], offset: number): Scope[] {
  let best: Scope | null = null;
  for (const scope of scopes) {
    if (scope.start <= offset && offset < scope.end) {
      if (best === null || scope.start > best.start) best = scope;
    }
  }
  const chain: Scope[] = [];
  let current: Scope | null = best;
  while (current !== null) {
    chain.push(current);
    current = current.parent;
  }
  chain.reverse();
  return chain;
}

function functionScopes(chain: Scope[]): string[] {
  return chain.filter((scope) => scope.kind === "function").map((scope) => scope.qualified);
}

const FNM_CACHE = new Map<string, RegExp>();

function fnmatchTranslate(pattern: string): string {
  let out = "^";
  let index = 0;
  while (index < pattern.length) {
    const ch = pattern[index];
    if (ch === "*") {
      out += ".*";
      index += 1;
      continue;
    }
    if (ch === "?") {
      out += ".";
      index += 1;
      continue;
    }
    if (ch === "[") {
      let next = index + 1;
      let negated = false;
      if (next < pattern.length && pattern[next] === "!") {
        negated = true;
        next += 1;
      }
      if (next < pattern.length && pattern[next] === "]") next += 1;
      while (next < pattern.length && pattern[next] !== "]") next += 1;
      if (next >= pattern.length) {
        out += "\\[";
        index += 1;
        continue;
      }
      let stuff = pattern.slice(index + 1, next);
      if (negated) stuff = "^" + stuff.slice(1);
      else if (stuff.startsWith("^") || stuff.startsWith("[")) stuff = "\\" + stuff;
      out += "[" + stuff.replace(/\\/g, "\\\\") + "]";
      index = next + 1;
      continue;
    }
    out += escapeRegExp(ch);
    index += 1;
  }
  return out + "$";
}

function fnmatchCase(name: string, pattern: string): boolean {
  let regex = FNM_CACHE.get(pattern);
  if (regex === undefined) {
    regex = new RegExp(fnmatchTranslate(pattern));
    FNM_CACHE.set(pattern, regex);
  }
  return regex.test(name);
}

function contextOf(relPath: string): Context {
  for (const [pattern, context] of THREAD_CONTEXT_RULES) {
    if (fnmatchCase(relPath, pattern)) return context;
  }
  return CTX_FOREIGN;
}

function collectFiles(scanDir: string): string[] {
  if (!isDirectory(scanDir)) return [];
  return walkFiles(scanDir).filter((file) => file.endsWith(".cpp") || file.endsWith(".hpp"));
}

function displayPath(file: string, scanDir: string): string {
  const rootRel = relativeWithin(ROOT, file);
  if (rootRel !== null) return toPosix(rootRel);
  return toPosix(relativeWithin(scanDir, file) ?? path.basename(file));
}

function lineStarts(text: string): number[] {
  const starts = [0];
  for (let index = 0; index < text.length; index += 1) {
    if (text[index] === "\n") starts.push(index + 1);
  }
  return starts;
}

function lineOf(starts: number[], offset: number): number {
  let low = 0;
  let high = starts.length - 1;
  while (low < high) {
    const mid = Math.floor((low + high + 1) / 2);
    if (starts[mid] <= offset) low = mid;
    else high = mid - 1;
  }
  return low + 1;
}

function scanFile(relPath: string, text: string): Violation[] {
  const masked = maskCommentsAndLiterals(text);
  const scopes = buildScopes(masked);
  const starts = lineStarts(text);
  if (contextOf(relPath) !== CTX_FOREIGN) return [];
  const allowed = FOREIGN_MAIN_THREAD_SCOPES.get(relPath) ?? EMPTY_SCOPES;
  const violations: Violation[] = [];
  const seen = new Set<string>();
  const sourceLines = text.split("\n");
  const patterns = USING_NAMESPACE_GODOT.test(masked)
    ? GODOT_API_PATTERNS
    : GODOT_API_PATTERNS.slice(0, 1);
  for (const [symbol, pattern] of patterns) {
    for (const match of masked.matchAll(new RegExp(pattern, "g"))) {
      const offset = match.index ?? 0;
      const chain = chainAt(scopes, offset);
      const functions = functionScopes(chain);
      if (functions.some((name) => allowed.has(name))) continue;
      const line = lineOf(starts, offset);
      const record = `${relPath}:${line}`;
      if (seen.has(record)) continue;
      seen.add(record);
      const sourceLine = sourceLines[line - 1] ?? "";
      const snippet = Array.from(sourceLine.replace(/\r+$/, "").trim()).slice(0, SNIPPET_MAX).join("");
      violations.push([
        relPath,
        line,
        snippet,
        symbol,
        functions.length > 0 ? functions[functions.length - 1] : "",
      ]);
    }
  }
  return violations;
}

function mainThreadGodotFunctions(files: ReadonlyMap<string, string>): Set<string> {
  const names = new Set<string>();
  for (const [rel, text] of files) {
    if (contextOf(rel) !== CTX_MAIN) continue;
    const masked = maskCommentsAndLiterals(text);
    const scopes = buildScopes(masked);
    for (const match of masked.matchAll(/\bgodot::[A-Za-z_]\w*/g)) {
      const functions = functionScopes(chainAt(scopes, match.index ?? 0));
      if (functions.length > 0) names.add(functions[functions.length - 1]);
    }
  }
  return names;
}

function crossFileViolations(files: ReadonlyMap<string, string>): Violation[] {
  const violations: Violation[] = [];
  const definitions = mainThreadGodotFunctions(files);
  if (definitions.size === 0) return violations;
  for (const [rel, text] of files) {
    if (contextOf(rel) !== CTX_FOREIGN) continue;
    const masked = maskCommentsAndLiterals(text);
    const starts = lineStarts(text);
    const sourceLines = text.split("\n");
    for (const name of definitions) {
      const exempt = CROSS_FILE_EXEMPTIONS.some(([pattern]) => pattern.test(name));
      if (exempt) continue;
      const target = name.startsWith("game_develop_autopilot::composition::")
        ? name.slice("game_develop_autopilot::".length) : name;
      const pattern = new RegExp(`\\b${escapeRegExp(target)}\\s*\\(`, "g");
      for (const match of masked.matchAll(pattern)) {
        const offset = match.index ?? 0;
        const before = masked.slice(0, offset);
        const linePrefix = before.slice(before.lastIndexOf("\n") + 1);
        if (/\.\s*$|->\s*$/.test(linePrefix)) continue;
        if (/^\s*(?:inline\s+|static\s+|virtual\s+|extern\s+)*(?:void|bool|int|auto|const\s+[\w:]+|[\w:]+(?:\s*[*&])?)\s+(?:[A-Za-z_]\w*::)*$/.test(linePrefix)) continue;
        const line = lineOf(starts, offset);
        const snippet = Array.from(sourceLines[line - 1]?.trim() ?? "").slice(0, SNIPPET_MAX).join("");
        violations.push([rel, line, snippet, "cross-file", name]);
      }
    }
  }
  return violations;
}

function runSelfTests(): number {
  const fixtureRel = "src/self_test/fixture.cpp";
  const context = contextOf(fixtureRel);
  if (context !== CTX_FOREIGN) {
    console.error(
      `self-test FAIL: foreign/${context}: 样本路径被 THREAD_CONTEXT_RULES 覆盖, 请更换自测样本路径`,
    );
    return 1;
  }
  const badInFunction = "namespace game_develop_autopilot {\nvoid f() { auto* e = godot::Engine::get_singleton(); }\n}";
  const hits = scanFile(fixtureRel, badInFunction);
  if (!hits.some((hit) => hit[4].split("::").at(-1) === "f")) {
    const scopes = JSON.stringify([...new Set(hits.map((hit) => hit[4]))].sort());
    console.error(`self-test FAIL: 违规且函数链含 f/${hits.length} 条, 函数链 ${scopes}`);
    return 1;
  }
  const bareCall = "namespace game_develop_autopilot {\nvoid f() { using namespace godot; auto* e = Engine::get_singleton(); }\n}";
  if (scanFile(fixtureRel, bareCall).length === 0) {
    console.error("self-test FAIL: using namespace godot bare Engine:: call not detected");
    return 1;
  }
  const badAtGlobalScope = "auto* o = godot::OS::get_singleton();";
  if (scanFile(fixtureRel, badAtGlobalScope).length === 0) {
    console.error("self-test FAIL: >=1 violation/0 hits: 全局作用域 godot::OS 未报违规");
    return 1;
  }
  for (const name of ["godot_internal.hpp", "program_step.hpp", "program_runner.hpp", "executor.hpp"]) {
    if (!scanFile(`src/composition/${name}`, badInFunction).length) {
      console.error(`self-test FAIL: ${name} 不应访问引擎`);
      return 1;
    }
  }
  const mainRel = "src/composition/engine.cpp";
  const mainHits = scanFile(mainRel, "auto* e = godot::Engine::get_singleton();");
  if (mainHits.length > 0) {
    console.error(`self-test FAIL: 0 violations/${mainHits.length} hits: main 分类文件不应报违规`);
    return 1;
  }
  const allowedRel = "src/core/observability/thread_guard_fixture.cpp";
  const allowedText = 'void game_develop_autopilot::ThreadGuardFixture::exempt_call() { godot::FileAccess::exists("x"); }';
  const allowedHits = scanFile(allowedRel, allowedText);
  if (allowedHits.length > 0) {
    console.error(`self-test FAIL: 0 violations/${allowedHits.length} hits: 豁免作用域内调用不应报违规`);
    return 1;
  }
  const literalHits = scanFile(fixtureRel, 'auto* s = "godot::Engine";');
  if (literalHits.length > 0) {
    console.error(`self-test FAIL: 0 violations/${literalHits.length} hits: 字符串字面量未被词法剥离`);
    return 1;
  }
  const nonWhitelisted = "namespace game_develop_autopilot {\nvoid f() { godot::TCPServer server; }\n}";
  if (scanFile(fixtureRel, nonWhitelisted).length === 0) {
    console.error("self-test FAIL: 白名单外 godot::TCPServer 未报违规");
    return 1;
  }
  const declarationType = "namespace game_develop_autopilot {\nstruct Entry { godot::String name; };\n}";
  if (scanFile(fixtureRel, declarationType).length === 0) {
    console.error("self-test FAIL: 声明型 godot::String 未报违规");
    return 1;
  }
  const nonExemptFn = "namespace game_develop_autopilot {\nvoid unregistered() { godot::Engine::get_singleton(); }\n}";
  if (scanFile(allowedRel, nonExemptFn).length === 0) {
    console.error("self-test FAIL: thread_guard_fixture 非豁免函数未报违规");
    return 1;
  }
  const multilineExempt = 'void game_develop_autopilot::ThreadGuardFixture::exempt_multiline() {\n  godot::String a;\n  godot::FileAccess::open("x", godot::FileAccess::READ);\n}';
  if (scanFile(allowedRel, multilineExempt).length > 0) {
    console.error("self-test FAIL: 多行豁免函数体被误报");
    return 1;
  }
  const qualifiedText = "namespace game_develop_autopilot {\nvoid game_develop_autopilot::ThreadGuardFixture::exempt_call() { godot::Engine::get_singleton(); }\n}";
  const qualifiedHits = scanFile(allowedRel, qualifiedText);
  if (qualifiedHits.length > 0) {
    console.error(`self-test FAIL: 全限定定义被双前缀误判/${qualifiedHits.length} 条`);
    return 1;
  }
  const crossFiles = new Map<string, string>([
    ["src/composition/reflection.cpp",
      "namespace game_develop_autopilot::composition { void godot_probe() { godot::Engine::get_singleton(); } }"],
    ["src/core/self_test_fixture.cpp", "composition::godot_probe();"],
  ]);
  if (crossFileViolations(crossFiles).length === 0) {
    console.error("self-test FAIL: 跨文件反查未捕获外线程对主线程函数的直接调用");
    return 1;
  }
  const exemptFiles = new Map<string, string>([
    ["src/util/probe.cpp",
      "namespace game_develop_autopilot { namespace util { void probe() { godot::Engine::get_singleton(); } } }"],
    ["src/core/self_test_fixture.cpp", "game_develop_autopilot::util::probe();"],
  ]);
  if (crossFileViolations(exemptFiles).length !== 0) {
    console.error("self-test FAIL: util 显式豁免未生效");
    return 1;
  }
  const quoteInComment =
    '// "using namespace godot;\nnamespace game_develop_autopilot { void f() { godot::Engine::get_singleton(); } }\n';
  if (scanFile(fixtureRel, quoteInComment).length === 0) {
    console.error("self-test FAIL: comment quote corrupts literal masking");
    return 1;
  }
  const unqualifiedWithoutUsing =
    'namespace game_develop_autopilot { void f() { Object::foo(); } }';
  if (scanFile(fixtureRel, unqualifiedWithoutUsing).length !== 0) {
    console.error("self-test FAIL: unqualified Object:: without using namespace godot was flagged");
    return 1;
  }
  const memberAndDeclarationFiles = new Map<string, string>([
    ["src/core/editor_coords.cpp",
      "void godot_probe() { godot::Engine::get_singleton(); }"],
    ["src/core/self_test_fixture.cpp",
      "void godot_probe();\nvoid f(Probe* p) { p->godot_probe(); Probe q; q.godot_probe(); }"],
  ]);
  if (crossFileViolations(memberAndDeclarationFiles).length !== 0) {
    console.error("self-test FAIL: member calls and declarations were flagged as cross-file violations");
    return 1;
  }
  console.log("main-thread-guard self-test OK");
  return 0;
}

function main(): number {
  const args = process.argv.slice(2);
  if (args.length === 1 && args[0] === "--self-test") return runSelfTests();
  const scanDir = args.length > 0 ? path.resolve(args[0]) : SCAN_DIR;
  const decodeErrors: string[] = [];
  const violations: Violation[] = [];
  const sources = new Map<string, string>();
  for (const file of collectFiles(scanDir)) {
    const rel = displayPath(file, scanDir);
    let data: Buffer;
    try {
      data = readBytes(file);
    } catch (error) {
      decodeErrors.push(`${rel}: read error: ${(error as Error).message}`);
      continue;
    }
    let text: string;
    try {
      text = decodeUtf8Strict(data);
    } catch (error) {
      decodeErrors.push(`${rel}: decode error: ${(error as Error).message}`);
      continue;
    }
    violations.push(...scanFile(rel, text));
    sources.set(rel, text);
  }
  violations.push(...crossFileViolations(sources));
  if (decodeErrors.length > 0) {
    for (const item of decodeErrors) console.error(item);
    return 2;
  }
  if (violations.length > 0) {
    for (const [rel, line, snippet] of violations) console.log(`${rel}:${line}: ${snippet}`);
    return 1;
  }
  console.log("main-thread-guard OK");
  return 0;
}

process.exitCode = main();
