import fs from "node:fs";
import os from "node:os";
import path from "node:path";

import { describe, expect, spyOn, test } from "bun:test";

import { buildParallel, cacheEntry, configureCacheFresh, configureImpl, generatorChanged, preserveFailureScene, purge, run } from "./cmake";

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

describe("cmake configure resilience", () => {
  test("purge tolerates a missing target and cacheEntry tolerates an unreadable cache", () => {
    const dir = fs.mkdtempSync(path.join(os.tmpdir(), "gda-cmake-resilience-"));
    try {
      expect(() => purge(path.join(dir, "missing"))).not.toThrow();
      expect(cacheEntry(dir, "CMAKE_CXX_COMPILER")).toBeNull();
    } finally {
      fs.rmSync(dir, { recursive: true, force: true });
    }
  });

  test("buildParallel falls back when a higher-priority key is malformed", () => {
    const dir = fs.mkdtempSync(path.join(os.tmpdir(), "gda-cmake-jobs-"));
    try {
      const cache = path.join(dir, "CMakeCache.txt");
      fs.writeFileSync(cache, "GDA_COMPILE_JOBS_EFFECTIVE:STRING=bad\nGDA_COMPILE_JOBS:STRING=4\n", "utf8");
      expect(buildParallel(cache)).toBe("4");
    } finally {
      fs.rmSync(dir, { recursive: true, force: true });
    }
  });

  test("generatorChanged rejects Ninja Multi-Config when a portable default is expected", () => {
    const dir = fs.mkdtempSync(path.join(os.tmpdir(), "gda-cmake-generator-"));
    try {
      fs.writeFileSync(path.join(dir, "CMakeCache.txt"), "CMAKE_GENERATOR:INTERNAL=Ninja Multi-Config\n", "utf8");
      expect(generatorChanged(dir, false)).toBe(true);
    } finally {
      fs.rmSync(dir, { recursive: true, force: true });
    }
  });

  test("configureCacheFresh invalidates when the launcher policy changes", () => {
    const dir = fs.mkdtempSync(path.join(os.tmpdir(), "gda-cmake-stamp-"));
    try {
      fs.writeFileSync(path.join(dir, "CMakeCache.txt"), "CMAKE_GENERATOR:INTERNAL=Ninja\n", "utf8");
      fs.writeFileSync(path.join(dir, ".gda-configure-stamp"), "none", "utf8");
      expect(configureCacheFresh(dir, "none", 0)).toBe(true);
      expect(configureCacheFresh(dir, "sccache", 0)).toBe(false);
    } finally {
      fs.rmSync(dir, { recursive: true, force: true });
    }
  });

  test("preserveFailureScene survives a statSync race on a source file", () => {
    const dir = fs.mkdtempSync(path.join(os.tmpdir(), "gda-cmake-scene-"));
    const cache = path.join(dir, "CMakeCache.txt");
    fs.writeFileSync(cache, "CMAKE_GENERATOR:INTERNAL=Ninja\n", "utf8");
    const stat = fs.statSync;
    const spy = spyOn(fs, "statSync").mockImplementation(((target: string, options?: unknown) => {
      if (target === cache) throw new Error("ENOENT: source disappeared");
      return stat(target, options as never);
    }) as never);
    try {
      expect(preserveFailureScene("debug", dir)).not.toBeNull();
    } finally {
      spy.mockRestore();
      fs.rmSync(dir, { recursive: true, force: true });
    }
  });

  test("generator mismatch retry writes the stamp and reports diagnostics on failure", async () => {
    const buildDir = fs.mkdtempSync(path.join(os.tmpdir(), "gda-cmake-configure-"));
    const target = path.join(buildDir, "debug");
    fs.mkdirSync(target, { recursive: true });
    const cache = path.join(target, "CMakeCache.txt");
    const stamp = path.join(target, ".gda-configure-stamp");
    const hadCache = fs.existsSync(cache);
    const previousCache = hadCache ? fs.readFileSync(cache) : null;
    const hadStamp = fs.existsSync(stamp);
    const previousStamp = hadStamp ? fs.readFileSync(stamp) : null;
    fs.writeFileSync(cache, "CMAKE_GENERATOR:INTERNAL=Ninja\n", "utf8");
    if (hadStamp) fs.unlinkSync(stamp);
    const attempts: string[] = [];
    const diagnostics: string[] = [];
    try {
      const ok = await configureImpl(
        "debug",
        async () => {
          attempts.push("run");
          if (attempts.length === 1) fs.writeFileSync(cache, "CMAKE_GENERATOR:INTERNAL=Unix Makefiles\n", "utf8");
          return attempts.length === 2;
        },
        (name) => diagnostics.push(name),
        buildDir,
      );
      expect(ok).toBe(true);
      expect(attempts).toHaveLength(2);
      expect(fs.existsSync(stamp)).toBe(true);

      attempts.length = 0;
      diagnostics.length = 0;
      if (hadStamp) fs.unlinkSync(stamp);
      expect(await configureImpl("debug", async () => {
        attempts.push("run");
        fs.writeFileSync(cache, "CMAKE_GENERATOR:INTERNAL=Unix Makefiles\n", "utf8");
        return false;
      }, (name) => diagnostics.push(name), buildDir)).toBe(false);
      expect(diagnostics.length).toBeGreaterThanOrEqual(2);
    } finally {
      if (previousCache !== null) fs.writeFileSync(cache, previousCache);
      else if (fs.existsSync(cache)) fs.unlinkSync(cache);
      if (previousStamp !== null) fs.writeFileSync(stamp, previousStamp);
      else if (fs.existsSync(stamp)) fs.unlinkSync(stamp);
      fs.rmSync(buildDir, { recursive: true, force: true });
    }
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
    ].join("\n"), ["-DCMAKE_C_COMPILER_LAUNCHER=", "-DGDA_NO_SCCACHE=OFF"]);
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
    ].join("\n"), ["-DCMAKE_BUILD_TYPE=Release", "-DGDA_IS_CI=ON", "-DGDA_NATIVE_ARCH=ON"]);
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
    ].join("\n"), ["-DCMAKE_BUILD_TYPE=Release"]);
    expect(result.exitCode).toBe(0);
    expect(result.output).toContain("[gda] LTO: thin");
  }, 30000);

  test("Lto.cmake falls through to MSVC LTCG when clang-cl lacks lld-link", () => {
    const source = fs.readFileSync(path.join(ROOT, "cmake", "Lto.cmake"), "utf8");
    const at = source.indexOf("if(NOT _gda_lld_link)");
    expect(at).toBeGreaterThan(-1);
    const noLld = source.slice(at, source.indexOf("    endif()", at));
    expect(noLld).not.toContain("return()");
    const fallback = source.indexOf("[gda] LTO: ThinLTO unsupported by compiler/linker; trying MSVC LTCG");
    expect(fallback).toBeGreaterThan(-1);
    expect(source.slice(fallback, source.indexOf("# ── MSVC"))).not.toContain("return()");
  });
});
