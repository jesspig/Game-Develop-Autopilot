import fs from "node:fs";
import os from "node:os";
import path from "node:path";

import { describe, expect, spyOn, test } from "bun:test";

import { run } from "./cmake";

describe("cmake tee runner", () => {
  test("pumps stderr to stderr and writes every byte to the tee log", async () => {
    const dir = fs.mkdtempSync(path.join(os.tmpdir(), "gda-cmake-pump-"));
    const logPath = path.join(dir, "build.log");
    const stdoutChunks: string[] = [];
    const stderrChunks: string[] = [];
    const asText = (chunk: unknown): string =>
      typeof chunk === "string" ? chunk : Buffer.from(chunk as Uint8Array).toString("utf8");
    const outSpy = spyOn(process.stdout, "write").mockImplementation((chunk: unknown) => {
      stdoutChunks.push(asText(chunk));
      return true;
    });
    const errSpy = spyOn(process.stderr, "write").mockImplementation((chunk: unknown) => {
      stderrChunks.push(asText(chunk));
      return true;
    });
    try {
      const script = [
        "const out = 'O'.repeat(100000);",
        "const err = 'E'.repeat(100000);",
        "for (let i = 0; i < 20; i++) { process.stdout.write(out); process.stderr.write(err); }",
      ].join("; ");
      expect(await run(["bun", "-e", script], { logPath })).toBe(true);
    } finally {
      outSpy.mockRestore();
      errSpy.mockRestore();
    }
    const stdout = stdoutChunks.join("");
    const stderr = stderrChunks.join("");
    expect(stderr.includes("E".repeat(1000))).toBe(true);
    expect(stdout.includes("E".repeat(1000))).toBe(false);
    expect(stdout.includes("O".repeat(1000))).toBe(true);
    const log = fs.readFileSync(logPath, "utf8").split("\n").slice(1).join("\n");
    expect(log.split("O").length - 1).toBe(2000000);
    expect(log.split("E").length - 1).toBe(2000000);
    expect(log).toContain("[exit 0]");
    fs.rmSync(dir, { recursive: true, force: true });
  });
});

describe("GDA cmake modules", () => {
  const ROOT = path.resolve(import.meta.dir, "..", "..");
  const ninja = Bun.which("ninja");
  const clangCl = Bun.which("clang-cl");
  const sccache = Bun.which("sccache");

  function configure(name: string, cmakelists: string, extra: string[] = []) {
    const dir = fs.mkdtempSync(path.join(os.tmpdir(), "gda-cmake-mod-"));
    try {
      fs.writeFileSync(path.join(dir, "CMakeLists.txt"), cmakelists.replaceAll("__ROOT__", ROOT.replaceAll("\\", "/")), "utf8");
      const args = ["cmake", "-S", dir, "-B", path.join(dir, "build")];
      if (ninja) {
        args.push("-G", "Ninja", `-DCMAKE_MAKE_PROGRAM=${ninja}`);
      }
      if (clangCl) {
        args.push(`-DCMAKE_C_COMPILER=${clangCl}`, `-DCMAKE_CXX_COMPILER=${clangCl}`);
        args.push("-DCMAKE_C_FLAGS=--target=x86_64-pc-windows-msvc");
        args.push("-DCMAKE_CXX_FLAGS=--target=x86_64-pc-windows-msvc");
      }
      args.push(...extra);
      const result = Bun.spawnSync(args, { cwd: ROOT, stdout: "pipe", stderr: "pipe" });
      const output = result.stdout.toString() + result.stderr.toString();
      const cacheFile = path.join(dir, "build", "CMakeCache.txt");
      return { exitCode: result.exitCode, output, cache: fs.existsSync(cacheFile) ? fs.readFileSync(cacheFile, "utf8") : "" };
    } finally {
      fs.rmSync(dir, { recursive: true, force: true });
    }
  }

  test("Cache.cmake forces an auto launcher over an empty cache entry", () => {
    if (!sccache || !clangCl) return;
    const result = configure("cache", [
      "cmake_minimum_required(VERSION 3.28)",
      "project(CacheProbe C)",
      "list(PREPEND CMAKE_MODULE_PATH \"__ROOT__/cmake\")",
      "include(Cache)",
    ].join("\n"), ["-DCMAKE_C_COMPILER_LAUNCHER=", "-DGDA_NO_SCCACHE=OFF"], 30000);
    expect(result.exitCode).toBe(0);
    expect(result.cache).toContain(`CMAKE_C_COMPILER_LAUNCHER:STRING=${sccache.replaceAll("\\", "/")}`);
    expect(result.cache).toContain(`GDA_AUTO_C_COMPILER_LAUNCHER:INTERNAL=${sccache.replaceAll("\\", "/")}`);
  }, 30000);

  test("Platform.cmake honors cached GDA_IS_CI and CompilerOptions links Threads", () => {
    if (!clangCl) return;
    const result = configure("options", [
      "cmake_minimum_required(VERSION 3.28)",
      "project(OptionProbe C CXX)",
      "list(PREPEND CMAKE_MODULE_PATH \"__ROOT__/cmake\")",
      "include(Platform)",
      "include(CompilerOptions)",
      "get_directory_property(_opts COMPILE_OPTIONS)",
      "get_directory_property(_libs LINK_LIBRARIES)",
      'message(STATUS "PROBE_GDA_IS_CI=${GDA_IS_CI}")',
      'message(STATUS "PROBE_COMPILE_OPTIONS=${_opts}")',
      'message(STATUS "PROBE_LINK_LIBRARIES=${_libs}")',
    ].join("\n"), ["-DCMAKE_BUILD_TYPE=Release", "-DGDA_IS_CI=ON", "-DGDA_NATIVE_ARCH=ON"], 30000);
    expect(result.exitCode).toBe(0);
    expect(result.output).toContain("PROBE_GDA_IS_CI=ON");
    expect(result.output).not.toContain("/arch:AVX2");
    expect(result.output).toContain("PROBE_LINK_LIBRARIES=Threads::Threads");
  }, 30000);

  test("Lto.cmake detects lld on CMake 3.28 without linker id", () => {
    if (!clangCl) return;
    const result = configure("lto", [
      "cmake_minimum_required(VERSION 3.28)",
      "project(LtoProbe C CXX)",
      "list(PREPEND CMAKE_MODULE_PATH \"__ROOT__/cmake\")",
      "unset(CMAKE_CXX_COMPILER_LINKER_ID)",
      "include(Lto)",
    ].join("\n"), ["-DCMAKE_BUILD_TYPE=Release"], 30000);
    expect(result.exitCode).toBe(0);
    expect(result.output).toContain("[gda] LTO: thin");
  }, 30000);
});
