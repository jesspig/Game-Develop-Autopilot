import fs from "node:fs";
import os from "node:os";
import path from "node:path";

import { ROOT, comparePosix, decodeUtf8Strict, isDirectory, readBytes, toPosix, walkFiles } from "./guard_support";

const PLATFORM_PREFIX = "src/cli/platform/";

const RULES: ReadonlyArray<{ name: string; pattern: RegExp }> = [
  { name: "win32-header", pattern: /#\s*include\s*[<"](?:windows|shellapi|tlhelp32|winsock2|winbase|winhttp|process|io)\.h[>"]/i },
  { name: "posix-header", pattern: /#\s*include\s*<(?:unistd|dirent|limits|pthread)\.h>/ },
  { name: "posix-header", pattern: /#\s*include\s*<sys\/[a-z0-9_]+\.h>/ },
  { name: "win32-macro", pattern: /\b(?:_WIN32|_WIN64|_MSC_VER|WIN32_LEAN_AND_MEAN|NOMINMAX|__declspec|__cdecl|WINAPI|CALLBACK)\b/ },
  { name: "platform-macro", pattern: /\b(?:__APPLE__|__linux__|__MACH__|__unix__|__FreeBSD__)\b/ },
  { name: "conditional-compilation", pattern: /^\s*#\s*(?:if|ifdef|ifndef|elif|else|endif)\b/ },
  { name: "win32-api", pattern: /\b(?:CreateProcess(?:W|A)|CreateFile(?:W|A)|CreateDirectory(?:W|A)|GetModuleFileName(?:W|A)|GetEnvironmentVariable(?:W|A)|MoveFileEx(?:W|A)|ReplaceFile(?:W|A)|EnumWindows|PostMessage(?:W|A)|TerminateProcess|OpenProcess|HMODULE|LPCWSTR|DWORD)\b/ },
  { name: "posix-api", pattern: /\b(?:fork|execl|execle|execlp|execv|execve|execvp|execvpe|setsid|killpg|nanosleep|readlink|waitpid|opendir|closedir)\s*\(/ },
];

export function isPlatformIsolated(relative: string): boolean {
  return relative.startsWith(PLATFORM_PREFIX);
}

export function scanSource(relative: string, text: string): string[] {
  if (isPlatformIsolated(relative)) return [];
  const hits: string[] = [];
  const lines = text.split("\n");
  for (let index = 0; index < lines.length; index += 1) {
    const line = lines[index];
    for (const rule of RULES) {
      if (rule.pattern.test(line)) {
        hits.push(relative + ":" + String(index + 1) + ": " + rule.name + ": " + line.trim());
      }
    }
  }
  return hits;
}

function collectFiles(root: string): string[] {
  const scanRoot = path.join(root, "src", "cli");
  const found: string[] = [];
  if (!isDirectory(scanRoot)) return found;
  for (const file of walkFiles(scanRoot)) {
    if (file.endsWith(".cpp") || file.endsWith(".hpp")) found.push(file);
  }
  return found.sort((a, b) => comparePosix(toPosix(path.relative(root, a)), toPosix(path.relative(root, b))));
}

function runSelfTests(): number {
  const negatives: Array<[string, string]> = [
    ["src/cli/model/envelope.cpp", '#include <windows.h>'],
    ["src/cli/main.cpp", "#ifdef _WIN32"],
    ["src/cli/model/json_text.cpp", "#include <unistd.h>"],
    ["src/cli/spec/command_spec.cpp", "DWORD count = 0;"],
    ["src/cli/model/json_value.cpp", "  #endif"],
    ["src/cli/model/envelope.cpp", '#include <Windows.h>'],
    ["src/cli/model/json_text.cpp", 'CreateProcessA("x")'],
    ["src/cli/model/json_value.cpp", 'execlp("x")'],
  ];
  for (const [relative, text] of negatives) {
    if (scanSource(relative, text).length < 1) {
      console.error("self-test FAIL: expected one violation: " + relative + " / " + text);
      return 1;
    }
  }
  const positives: Array<[string, string]> = [
    ["src/cli/model/envelope.cpp", '#include "platform/platform.hpp"'],
    ["src/cli/platform/platform_win32.cpp", '#include <windows.h>'],
    ["src/cli/platform/process_posix.cpp", '#if defined(__APPLE__)'],
    ["src/cli/main.cpp", "const int code = 0;"],
  ];
  for (const [relative, text] of positives) {
    if (scanSource(relative, text).length !== 0) {
      console.error("self-test FAIL: expected no violation: " + relative + " / " + text);
      return 1;
    }
  }
  const temp = fs.mkdtempSync(path.join(os.tmpdir(), "gda-platform-guard-"));
  try {
    const isolated = path.join(temp, "src", "cli", "model", "probe.cpp");
    fs.mkdirSync(path.dirname(isolated), { recursive: true });
    fs.writeFileSync(isolated, "#include <windows.h>\n", "utf8");
    const hits = check(temp);
    if (hits.length !== 1 || !hits[0]?.startsWith("src/cli/model/probe.cpp:1:")) {
      console.error("self-test FAIL: --root scan did not report isolated violation: " + JSON.stringify(hits));
      return 1;
    }
  } finally {
    fs.rmSync(temp, { recursive: true, force: true });
  }
  console.log("platform-isolation-guard self-test OK");
  return 0;
}

function check(root: string): string[] {
  const violations: string[] = [];
  for (const file of collectFiles(root)) {
    const relative = toPosix(path.relative(root, file));
    let text: string;
    try {
      text = decodeUtf8Strict(readBytes(file));
    } catch (error) {
      violations.push(relative + ": decode error: " + (error as Error).message);
      continue;
    }
    for (const hit of scanSource(relative, text)) violations.push(hit);
  }
  return violations;
}

function main(): number {
  const args = process.argv.slice(2);
  if (args.length === 1 && args[0] === "--self-test") return runSelfTests();
  const rootIndex = args.indexOf("--root");
  const root = rootIndex >= 0 ? path.resolve(args[rootIndex + 1] ?? ROOT) : ROOT;
  const violations = check(root);
  if (violations.length > 0) {
    for (const item of violations) console.log(item);
    return 1;
  }
  console.log("platform-isolation-guard OK (platform/ is the only conditional-compilation surface)");
  return 0;
}

process.exitCode = main();
