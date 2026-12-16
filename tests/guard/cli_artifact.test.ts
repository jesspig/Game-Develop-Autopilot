import { expect, test } from "bun:test";
import fs from "node:fs";
import path from "node:path";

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
