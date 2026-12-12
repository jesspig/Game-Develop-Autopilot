import fs from "node:fs";
import os from "node:os";
import path from "node:path";

import { ROOT, decodeUtf8Strict, readBytes } from "./guard_support";

type Diagnostics = string[];

const REQUEST = "src/cli/services/gcp/request.cpp";
const NET = "src/cli/platform/net_posix.cpp";
const CACHE = "src/cli/services/store/cache.cpp";
const CACHE_HPP = "src/cli/services/store/cache.hpp";
const DRIVER = "src/cli/app/commands/driver.cpp";
const SMOKE = "tests/engine/smoke.ts";
const WORKFLOW = ".github/workflows/engine-smoke.yml";
const DEVTOOLS_MAIN = "devtools/main.ts";
const HARNESS = "devtools/commands/harness.ts";

function readText(root: string, relative: string): string {
  return decodeUtf8Strict(readBytes(path.join(root, ...relative.split("/"))));
}

function writeText(root: string, relative: string, text: string): void {
  const target = path.join(root, ...relative.split("/"));
  fs.mkdirSync(path.dirname(target), { recursive: true });
  fs.writeFileSync(target, text, "utf8");
}

function check(root: string): Diagnostics {
  const errors: Diagnostics = [];
  const request = readText(root, REQUEST);
  const net = readText(root, NET);
  const cache = readText(root, CACHE);
  const cacheHeader = readText(root, CACHE_HPP);
  const driver = readText(root, DRIVER);
  const smoke = readText(root, SMOKE);
  const workflow = readText(root, WORKFLOW);
  const devtoolsMain = readText(root, DEVTOOLS_MAIN);
  const harness = readText(root, HARNESS);
  if (/mt19937|random_device/.test(request)) errors.push(REQUEST + ": traceparent still uses a non-cryptographic engine");
  if (!/crypto_random_bytes/.test(request)) errors.push(REQUEST + ": no cryptographic random source");
  if (!/runtime_error/.test(request)) errors.push(REQUEST + ": random source failure is not surfaced");
  if (!/connect_start/.test(net) || !/remaining|spent/.test(net)) errors.push(NET + ": connect timeout does not subtract the first attempt");
  if (!/EAGAIN/.test(net) || !/EWOULDBLOCK/.test(net)) errors.push(NET + ": recv does not handle non-blocking reads");
  if (!/LockOutcome::Acquired/.test(cache) || !/lock_release/.test(cache)) errors.push(CACHE + ": clean_cache is not guarded by the cache lock");
  if (!/file_size/.test(cache)) errors.push(CACHE + ": byte count does not use binary file size");
  if (!/result.error/.test(cache) || !/std::string error;/.test(cacheHeader)) errors.push(CACHE + ": lock failure has no diagnostic result");
  if (/error == 0 && response.error_message.empty/.test(request)) errors.push(REQUEST + ": response failure still depends on non-contract fields");
  if (!/status == "ok" || response.status == "pending"/.test(request)) errors.push(REQUEST + ": response status is not classified by contract");
  if (!/unknown backend/.test(driver)) errors.push(DRIVER + ": unknown backend is silently accepted");
  if (/--mode\s+(?!"event")/.test(smoke)) errors.push(SMOKE + ": smoke must not expose --mode");
  if (!/headless-only/.test(smoke)) errors.push(SMOKE + ": headless-only contract missing");
  if (/mode gui|--mode gui|screenshot only|name: gui/.test(workflow)) errors.push(WORKFLOW + ": GUI smoke job must not be registered");
  if (/harness setup\s+--project <dir> \[--headless\]/.test(devtoolsMain)) errors.push(DEVTOOLS_MAIN + ": harness setup still exposes --headless");
  if (/setupCommandSequence\(project: string, headless/.test(harness)) errors.push(HARNESS + ": harness setup still has a GUI default");
  return errors;
}

function sample(root: string): string {
  writeText(root, REQUEST, [
    `std::uint64_t random_u64() {`,
    `  if (!crypto_random_bytes(&value, sizeof(value))) throw std::runtime_error("random");`,
    `  return value;`,
    `}`,
    `bool response_failed(const Response& response, std::string& message) {`,
    `  if (response.status == "ok" || response.status == "pending") return false;`,
    `  return true;`,
    `}`,
  ].join(String.fromCharCode(10)));
  writeText(root, NET, [
    `const auto connect_start = std::chrono::steady_clock::now();`,
    `const int remaining = timeout_millis - static_cast<int>(spent);`,
    `if (code == EAGAIN || code == EWOULDBLOCK) return timeout;`
  ].join(String.fromCharCode(10)));
  writeText(root, CACHE, [
    `if (lock.outcome != LockOutcome::Acquired) {`,
    `  result.error = "busy";`,
    `  return result;`,
    `}`,
    `const std::uintmax_t file_bytes = std::filesystem::file_size(full, size_error);`,
    `lock_release(lock_path);`
  ].join(String.fromCharCode(10)));
  writeText(root, CACHE_HPP, `std::string error;`);
  writeText(root, DRIVER, `return report_failure(context, "unknown backend: " + name);`);
  writeText(root, SMOKE, `smoke is headless-only`);
  writeText(root, WORKFLOW, `name: logic (Linux, headless)`);
  writeText(root, DEVTOOLS_MAIN, `harness setup --project <dir> (headless)`);
  writeText(root, HARNESS, `setupCommandSequence(project: string)`);
  return root;
}

function selfTest(): number {
  const temp = fs.mkdtempSync(path.join(os.tmpdir(), "gda-cli-reliability-guard-"));
  try {
    const good = sample(path.join(temp, "good"));
    if (check(good).length !== 0) {
      console.error("self-test FAIL: clean sample reported violations");
      return 1;
    }
    const cases: Array<[string, string, string, string]> = [
      ["engine", REQUEST, `mt19937`, "non-cryptographic engine"],
      ["connect", NET, `const int remaining = timeout_millis;`, "first attempt"],
      ["recv", NET, `if (code == EINTR) continue;`, "non-blocking reads"],
      ["bytes", CACHE, `bytes += static_cast<double>(text.size());`, "binary file size"],
      ["status", REQUEST, `if (response.error == 0 && response.error_message.empty()) return false;`, "contract"],
      ["backend", DRIVER, `if (find_backend(name) == nullptr) return true;`, "unknown backend"],
      ["smoke_mode", SMOKE, `--mode other`, "--mode"],
      ["workflow_gui", WORKFLOW, `name: gui (Windows, screenshot only)`, "GUI smoke job"],
      ["harness_headless", HARNESS, `setupCommandSequence(project: string, headless: boolean)`, "GUI default"],
    ];
    for (const [name, file, text, marker] of cases) {
      const dir = sample(path.join(temp, name));
      writeText(dir, file, text);
      if (!check(dir).some((message) => message.includes(marker))) {
        console.error("self-test FAIL: " + name + " drift not detected");
        return 1;
      }
    }
    console.log("cli-reliability-guard self-test OK");
    return 0;
  } finally {
    fs.rmSync(temp, { recursive: true, force: true });
  }
}

function main(): number {
  const args = process.argv.slice(2);
  if (args.includes("--self-test")) return selfTest();
  const index = args.indexOf("--root");
  const root = index >= 0 ? path.resolve(args[index + 1] ?? ROOT) : ROOT;
  try {
    const errors = check(root);
    if (errors.length > 0) {
      for (const error of errors) console.error("cli-reliability-guard: " + error);
      return 1;
    }
    console.log("cli-reliability-guard: CLI reliability contracts aligned");
    return 0;
  } catch (error) {
    console.error("cli-reliability-guard: " + (error as Error).message);
    return 2;
  }
}

process.exitCode = main();
