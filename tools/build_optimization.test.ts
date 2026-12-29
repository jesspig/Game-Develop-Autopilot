import { afterAll, describe, expect, test } from "bun:test";
import fs from "node:fs";
import os from "node:os";
import path from "node:path";

const ROOT = path.resolve(import.meta.dir, "..");
const temp = fs.mkdtempSync(path.join(os.tmpdir(), "gda-build-opt-"));
const scriptPath = path.join(temp, "policy.cmake");
fs.writeFileSync(
  scriptPath,
  'include("$ENV{GDA_POLICY_INCLUDE_DIR}/BuildOptimization.cmake")\n' +
    'message(STATUS "GDA_POLICY compile=${_compile_jobs} link=${_link_jobs} unity=${GDA_UNITY_BATCH} effective=${GDA_COMPILE_JOBS_EFFECTIVE}")\n',
  "utf8",
);

afterAll(() => {
  fs.rmSync(temp, { recursive: true, force: true });
});

type Policy = {
  ok: boolean;
  output: string;
  compile: number;
  link: number;
  unity: number;
  effective: string;
};

function runPolicy(env: Record<string, string>, cpu: string, memMb: string): Policy {
  const cleanEnv: Record<string, string> = {};
  for (const key of ["PATH", "SystemRoot", "COMSPEC", "TMP", "TEMP", "PATHEXT"]) {
    if (process.env[key] !== undefined) cleanEnv[key] = process.env[key]!;
  }
  cleanEnv.GDA_POLICY_INCLUDE_DIR = path.join(ROOT, "cmake").replace(/\\/g, "/");
  cleanEnv.GDA_CPU_COUNT = cpu;
  cleanEnv.GDA_TOTAL_MEM_MB = memMb;
  for (const [key, value] of Object.entries(env)) cleanEnv[key] = value;
  const args = [
    "cmake",
    "-DGDA_COMPILE_JOBS=0",
    "-DGDA_LINK_JOBS=0",
    "-DGDA_UNITY_BATCH_SIZE=0",
    "-DGDA_MAX_COMPILE_MEM_MB=1500",
    "-DGDA_MAX_LINK_MEM_MB=4000",
    "-DGDA_UNITY_MEM_MB=500",
    "-P",
    scriptPath.replace(/\\/g, "/"),
  ];
  const result = Bun.spawnSync(args, { cwd: ROOT, env: cleanEnv });
  const output = result.stdout.toString() + result.stderr.toString();
  const match = /GDA_POLICY compile=(\S+) link=(\S+) unity=(\S+) effective=(\S+)/.exec(output);
  return {
    ok: result.exitCode === 0,
    output,
    compile: match ? Number(match[1]) : 0,
    link: match ? Number(match[2]) : 0,
    unity: match ? Number(match[3]) : 0,
    effective: match ? match[4] : "",
  };
}

describe("BuildOptimization policy", () => {
  test("compile and link pools share a single memory budget", () => {
    const memMb = 16384;
    const p = runPolicy({}, "16", String(memMb));
    expect(p.ok).toBe(true);
    const concurrentLinks = Math.min(p.link, p.compile);
    const peakMb = concurrentLinks * 4000 + (p.compile - concurrentLinks) * 1500;
    expect(peakMb).toBeLessThanOrEqual(memMb);
    expect(p.compile).toBeGreaterThanOrEqual(2);
    expect(p.link).toBeGreaterThanOrEqual(1);
  });

  test("unity batch is bounded by source count and parallelism, not the memory ratio", () => {
    const p = runPolicy({}, "64", "131072");
    expect(p.ok).toBe(true);
    expect(p.unity).toBeLessThanOrEqual(16);
    expect(p.unity).toBeGreaterThanOrEqual(2);
  });

  test("blank exported env overrides fall back to auto", () => {
    const p = runPolicy({ GDA_COMPILE_JOBS: "", GDA_LINK_JOBS: "", GDA_UNITY_BATCH_SIZE: "" }, "16", "16384");
    expect(p.ok).toBe(true);
    expect(p.effective).toMatch(/^[1-9][0-9]*$/);
    expect(p.unity).toBeGreaterThanOrEqual(2);
  });

  test("leading-zero overrides are normalized to canonical integers", () => {
    const p = runPolicy({ GDA_COMPILE_JOBS: "00", GDA_LINK_JOBS: "04", GDA_UNITY_BATCH_SIZE: "07" }, "16", "16384");
    expect(p.ok).toBe(true);
    expect(p.effective).toMatch(/^[1-9][0-9]*$/);
    expect(p.compile).toBeGreaterThanOrEqual(2);
    expect(p.link).toBe(4);
    expect(p.unity).toBe(7);
  });
});
