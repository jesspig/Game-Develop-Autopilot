import { describe, expect, test } from "bun:test";

import { renderProjectGodot } from "./jam";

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
