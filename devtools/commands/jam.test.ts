import fs from "node:fs";
import path from "node:path";

import { describe, expect, test } from "bun:test";

import { renderBrief, renderProjectGodot, type GameJamSample, type GameJamTheme } from "./jam";

describe("renderProjectGodot", () => {
  test("e2e variant enables the deployed editor plugin extension", () => {
    const content = renderProjectGodot("e2e", true);
    expect(content).toContain("[editor_plugins]");
    expect(content).toContain(
      'enabled=PackedStringArray("res://addons/game-develop-autopilot/game-develop-autopilot.gdextension")',
    );
  });

  test("default variant stays a plain jam project without the plugin entry", () => {
    const content = renderProjectGodot("my-jam");
    expect(content).not.toContain("[editor_plugins]");
    expect(content).toContain('config/name="my-jam"');
  });
});

describe("renderBrief", () => {
  test("emits theme design constraints required by jam.json", () => {
    const template = fs.readFileSync(
      path.join(import.meta.dir, "..", "templates", "gamejam", "brief.md"),
      "utf8",
    );
    const theme: GameJamTheme = {
      id: "sample_theme",
      theme: "测试主题",
      organizer: "Org",
      event: "Event",
      edition: "1",
      year: 2026,
      source: "Source",
      source_url: "https://example.com",
      tags: ["tag"],
      design_constraints: ["必须包含可玩关卡"],
      keywords: ["k1", "k2", "k3"],
      concept_ideas: ["i1", "i2", "i3"],
    };
    const sample: GameJamSample = {
      draw_id: "d1",
      drawn_at: "2026-01-01T00:00:00.000Z",
      keywords: ["k1", "k2", "k3"],
      concept_ideas: ["i1", "i2", "i3"],
    };
    const brief = renderBrief(template, theme, sample);
    expect(brief).toContain("## 创意约束");
    expect(brief).toContain("必须包含可玩关卡");
    expect(brief).not.toContain("{{design_constraints_section}}");
  });
});
