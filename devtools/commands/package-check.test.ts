import { describe, expect, test } from "bun:test";

import { GDEXTENSION_NAME } from "../lib/gdextension";
import { collectProblems } from "./package-check";

const ADDON = "addons/game-develop-autopilot";

function baseEntries(gdextension = ""): Array<{ name: string; data: Buffer }> {
  return [
    { name: ADDON + "/", data: Buffer.alloc(0) },
    { name: ADDON + "/" + GDEXTENSION_NAME, data: Buffer.from(gdextension, "utf8") },
  ];
}

describe("package zip entry validation", () => {
  test("rejects traversal, absolute paths, backslashes and duplicate files", () => {
    const entries = [
      ...baseEntries(),
      { name: ADDON + "/../../evil.dll", data: Buffer.from("evil") },
      { name: "/etc/passwd", data: Buffer.from("x") },
      { name: "C:\\evil.dll", data: Buffer.from("x") },
      { name: ADDON + "\\windows.dll", data: Buffer.from("x") },
      { name: ADDON + "/" + GDEXTENSION_NAME, data: Buffer.from("duplicate") },
    ];
    const problems = collectProblems(entries);
    expect(problems.some((item) => item.includes("不安全路径"))).toBe(true);
    expect(problems.some((item) => item.includes("重复文件"))).toBe(true);
  });

  test("rejects gdextension res paths that escape the addon", () => {
    const gdextension = [
      "[libraries]",
      'linux.debug.x86_64 = "res://addons/game-develop-autopilot/../../evil.so"',
    ].join("\n");
    const problems = collectProblems(baseEntries(gdextension));
    expect(problems.some((item) => item.includes("路径越界"))).toBe(true);
  });
});
