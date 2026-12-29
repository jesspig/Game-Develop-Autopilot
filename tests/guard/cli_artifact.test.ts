import { expect, spyOn, test } from "bun:test";
import { parseBuild, parseTest } from "../../devtools/main";
import { runBuild } from "../../devtools/commands/build";
import { runTests } from "../../devtools/commands/test";
import fs from "node:fs";
import path from "node:path";
import { writeZip } from "../../devtools/lib/zip";

const root = path.resolve(import.meta.dir, "../..");
const cmake = fs.readFileSync(path.join(root, "CMakeLists.txt"), "utf8");
const output = cmake.match(/set_target_properties\(gda_cli\s+PROPERTIES\s+OUTPUT_NAME\s+"([^"]+)"/)?.[1];

for (const workflow of ["ci", "release"]) {
  test(workflow + " consumes the CLI target name in all executable paths", () => {
    expect(output).toBeDefined();
    const yaml = fs.readFileSync(path.join(root, ".github/workflows", workflow + ".yml"), "utf8");
    const paths = [...yaml.matchAll(/build\/(?:debug|release)\/(?:Release\/)?(gda[\w-]*)/g)];
    expect(paths.length).toBeGreaterThan(0);
    for (const [, executable] of paths) expect(executable).toBe(output!);
  });
}

test("both release jobs validate the archive before uploading it", () => {
  const workflow = fs.readFileSync(path.join(root, ".github/workflows/release.yml"), "utf8");
  const jobs = workflow.split("- name: Upload CLI artifact");
  expect(jobs).toHaveLength(3);
  const check = "bun tests/guard/verify_cli_package.ts";
  const windows = jobs[0].slice(jobs[0].lastIndexOf("Compress-Archive"), jobs[0].lastIndexOf("tar -czf"));
  expect(windows).toContain(check + ' "dist/${name}.zip" dist/gda.exe');
  for (const job of jobs.slice(0, 2)) {
    const tar = job.lastIndexOf("tar -czf");
    expect(tar).toBeGreaterThan(0);
    expect(job.slice(tar, job.lastIndexOf("rm -f dist/gda"))).toContain(check);
  }
});

test("archive check rejects a missing binary, a stale payload and the wrong filename", () => {
  const work = path.join(root, ".handoff/evidence/packaging");
  fs.mkdirSync(work, { recursive: true });
  const dir = fs.mkdtempSync(path.join(work, "contract-"));
  const archive = path.join(dir, "candidate.zip");
  const binary = path.join(dir, "gda.exe");
  fs.writeFileSync(binary, "current");
  function check(message: string) {
    const result = Bun.spawnSync([process.execPath, path.join(root, "tests/guard/verify_cli_package.ts"), archive, binary]);
    expect(result.exitCode).not.toBe(0);
    expect(result.stderr.toString()).toContain(message);
  }
  check("Missing CLI archive");
  for (const [name, bytes, error] of [
    ["gda-cpp.exe", "current", "Unexpected CLI archive contents"],
    ["gda.exe", "stale", "CLI archive differs from build"],
  ]) {
    writeZip(archive, [{ name, data: Buffer.from(bytes), mtime: new Date() }]);
    check(error);
  }
  fs.unlinkSync(binary);
  check("Missing built CLI");
});

test("macOS publishes signed single-architecture binaries without AppleDouble sidecars", () => {
  const workflow = fs.readFileSync(path.join(root, ".github/workflows/release.yml"), "utf8");
  const cli = workflow.split("- name: Upload CLI artifact")[0];
  for (const [asset, arch] of [["macos-arm64", "arm64"], ["macos-x64", "x86_64"]]) {
    expect(cli).toMatch(new RegExp(`asset: ${asset}\\s+ext: ""\\s+arch: ${arch}`));
  }
  expect(cli).toContain('test "$(lipo -archs dist/gda)" = "${{ matrix.arch }}"');
  const signing = cli.lastIndexOf("codesign --force --sign - dist/gda");
  const verification = cli.lastIndexOf("codesign --verify --strict dist/gda");
  expect(signing).toBeGreaterThan(0);
  expect(verification).toBeGreaterThan(signing);
  expect(cli.lastIndexOf("COPYFILE_DISABLE=1 tar -czf")).toBeGreaterThan(verification);
});

test("macOS checks both release packages and missing binaries without publishing", () => {
  const script = fs.readFileSync(path.join(root, "tests/integration/macos_cli_package.sh"), "utf8");
  expect(script).toContain("for arch in arm64 x86_64");
  expect(script).toContain('-DCMAKE_OSX_ARCHITECTURES="$arch"');
  expect(script).toContain('bun tests/guard/verify_cli_package.ts "$archive" "$binary"');
  expect(script).toContain("Missing built CLI");
  expect(script).toContain('codesign --verify --strict "$binary"');
});

test("devtools build rejects --all with --target and empty target names", async () => {
  expect(() => parseBuild(["--all", "--target", "gda_cli"])).toThrow(/--all/);
  expect(() => parseBuild(["--target", "  "])).toThrow(/--target/);
  expect(await runBuild({ release: false, debug: false, all: true, targets: ["gda_cli"] })).toBe(1);
  expect(await runBuild({ release: false, debug: false, targets: [""] })).toBe(1);
});

test("devtools test rejects option-like --single and empty values", () => {
  expect(() => parseTest(["--single", ""])).toThrow();
  expect(() => parseTest(["--single", "--preset"])).toThrow();
  expect(() => parseTest(["--preset", ""])).toThrow();
});

test("devtools test returns failure on signal termination and passes subprocess env", () => {
  const spy = spyOn(Bun, "spawnSync").mockImplementation(((() => ({ exitCode: null })) as never));
  try {
    expect(runTests({ preset: "debug", single: null })).toBe(1);
    const options = spy.mock.calls[0]?.[1] as { env?: Record<string, string> } | undefined;
    expect(options?.env).toBeDefined();
  } finally {
    spy.mockRestore();
  }
});
