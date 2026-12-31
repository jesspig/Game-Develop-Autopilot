import { describe, expect, test } from "bun:test";

import { BRIDGE_SOURCES, PLATFORM_LIBS, unityBridgeSources } from "../lib/config";
import { EDITOR_PLUGIN_SCRIPT_NAME, GDEXTENSION_CONTENT, GDEXTENSION_NAME } from "../lib/gdextension";
import { collectProblems } from "./package-check";

const ADDON = "addons/game-develop-autopilot";

function baseEntries(gdextension = ""): Array<{ name: string; data: Buffer }> {
  return [
    { name: ADDON + "/", data: Buffer.alloc(0) },
    { name: ADDON + "/" + GDEXTENSION_NAME, data: Buffer.from(gdextension, "utf8") },
  ];
}

function completeEntries(): Array<{ name: string; data: Buffer }> {
  return [
    ...baseEntries(GDEXTENSION_CONTENT),
    ...Object.values(PLATFORM_LIBS).map((name) => ({ name: ADDON + "/" + name, data: Buffer.alloc(0) })),
    ...BRIDGE_SOURCES.map((name) => ({ name: ADDON + "/" + name, data: Buffer.alloc(0) })),
    { name: ADDON + "/" + EDITOR_PLUGIN_SCRIPT_NAME, data: Buffer.from("@tool\nextends EditorPlugin\n") },
    ...unityBridgeSources().map(rel => ({ name: "unity/GdaUnityBridge/" + rel, data: Buffer.alloc(0) })),
  ];
}

describe("package zip entry validation", () => {
  test("rejects traversal, absolute paths, backslashes and duplicate files", () => {
    const entries = [
      ...baseEntries(),
      { name: ADDON + "/../../evil.dll", data: Buffer.from("evil") },
      { name: "/etc/passwd", data: Buffer.from("x") },
      { name: "C:" + "\\evil.dll", data: Buffer.from("x") },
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

  test("requires the declared editor plugin script", () => {
    expect(collectProblems(completeEntries())).toEqual([]);
    const missing = completeEntries().filter((entry) => entry.name !== ADDON + "/" + EDITOR_PLUGIN_SCRIPT_NAME);
    const problems = collectProblems(missing);
    expect(problems.some((item) => item.includes(EDITOR_PLUGIN_SCRIPT_NAME))).toBe(true);
    const missingUnity = completeEntries().filter((entry) => !entry.name.startsWith("unity/"));
    expect(collectProblems(missingUnity).some((item) => item.includes("Unity 桥接源码"))).toBe(true);
  });

  test("rejects any entry beyond the generated package manifest", () => {
    const extras = [
      { name: "evil.sh", data: Buffer.from("evil") },
      { name: ADDON + "/surprise.gd", data: Buffer.from("evil") },
      { name: "addons/other/", data: Buffer.alloc(0) },
    ];
    const problems = collectProblems([...completeEntries(), ...extras]);
    for (const extra of extras) {
      expect(problems).toContain(`zip 内含清单外条目：${extra.name}`);
    }
  });
});
