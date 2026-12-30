import fs from "node:fs";
import path from "node:path";

import { describe, expect, test } from "bun:test";

import { renderBrief, renderProjectGodot, writeProjectIndex, type GameJamSample, type GameJamTheme } from "./jam";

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

describe("jam template and index safety", () => {
  const theme: GameJamTheme = {
    id: "sample_theme", theme: "测试主题", organizer: "Org", event: "Event",
    edition: "1", year: 2026, source: "Source", source_url: "https://example.com",
    tags: [], design_constraints: [], keywords: [], concept_ideas: [],
  };
  const sample: GameJamSample = {
    draw_id: "d1", drawn_at: "2026-01-01T00:00:00.000Z", keywords: [], concept_ideas: [],
  };

  test("prototype property placeholders are rejected as unknown", () => {
    const template = "{{theme}}{{source}}{{keywords}}{{concept_ideas}}{{design_constraints_section}}";
    expect(() => renderBrief(template + "{{__proto__}}", theme, sample)).toThrow("unknown template placeholder");
    expect(() => renderBrief(template + "{{constructor}}", theme, sample)).toThrow("unknown template placeholder");
  });

  test("index escapes table metacharacters and encodes link segments", () => {
    const root = fs.mkdtempSync(path.join(import.meta.dir, ".jam-index-"));
    try {
      const examplesDir = path.join(root, "examples");
      const projectPath = path.join(examplesDir, "dir with (paren) & #hash", "project.godot");
      const record = {
        name: "A\\|B [link]", slug: "a", hash8: "12345678", theme_id: "t",
        theme: "<script>", organizer: "", event: "", edition: "", year: 2026,
        source: "", source_url: "", design_constraints: [], tags: [],
        sampled: { keywords: [], concept_ideas: [] }, drawn_at: "",
        created_at: "2026-01-01T00:00:00.000Z", path: projectPath,
        relative_path: "dir with (paren) & #hash/project.godot",
      } as Parameters<typeof writeProjectIndex>[1][number];
      const index = writeProjectIndex(examplesDir, [record]);
      const content = fs.readFileSync(index, "utf8");
      const line = content.split("\n").find((row) => row.startsWith("| A")) ?? "";
      expect(line).toContain("A\\\\\\|B \\[link\\]");
      expect(line).toContain("<script>");
      expect(line).toContain("[打开](dir%20with%20%28paren%29%20%26%20%23hash/project.godot)");
      expect(content.split("\n").filter((row) => row.startsWith("|")).length).toBe(3);
    } finally {
      fs.rmSync(root, { recursive: true, force: true });
    }
  });
});
});
