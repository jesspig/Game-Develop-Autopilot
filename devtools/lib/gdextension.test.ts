import fs from "node:fs";
import os from "node:os";
import path from "node:path";

import { afterEach, describe, expect, test } from "bun:test";

import {
  EDITOR_PLUGIN_SCRIPT_NAME,
  GDEXTENSION_CONTENT,
  GDEXTENSION_NAME,
  generateGdextension,
  libraries,
} from "./gdextension";

const tempDirs: string[] = [];

afterEach(() => {
  for (const dir of tempDirs.splice(0)) {
    fs.rmSync(dir, { recursive: true, force: true });
  }
});

describe("gdextension content", () => {
  test("declares the addon plugin script under [plugin] for enabled entries", () => {
    expect(GDEXTENSION_CONTENT).toContain("[plugin]");
    expect(GDEXTENSION_CONTENT).toContain(`script = "${EDITOR_PLUGIN_SCRIPT_NAME}"`);
  });

  test("does not declare a script key under [configuration]", () => {
    const configuration = GDEXTENSION_CONTENT.split("[libraries]")[0] ?? "";
    const plugin = configuration.split("[plugin]")[1] ?? "";
    expect(configuration.split("[plugin]")[0]).not.toContain("script");
    expect(plugin).toContain("script");
  });

  test("libraries ignores ConfigFile comments and section trailers", () => {
    const text = [
      "[libraries] ; main libraries",
      '; linux.debug.x86_64 = "res://disabled/lib.so"',
      'linux.debug.x86_64 = "res://addons/game-develop-autopilot/libgame-develop-autopilot.so" ; debug build',
      "[other]",
      'windows.debug.x86_64 = "res://ignored.dll"',
    ].join("\n");
    expect(libraries(text)).toEqual([
      {
        key: "linux.debug.x86_64",
        path: "res://addons/game-develop-autopilot/libgame-develop-autopilot.so",
      },
    ]);
  });

  test("generateGdextension writes the extension and editor plugin script", () => {
    const dir = fs.mkdtempSync(path.join(os.tmpdir(), "gda-gdextension-"));
    tempDirs.push(dir);
    generateGdextension(dir);
    const written = fs.readFileSync(path.join(dir, GDEXTENSION_NAME), "utf8");
    expect(written).toContain("[plugin]");
    expect(fs.readFileSync(path.join(dir, EDITOR_PLUGIN_SCRIPT_NAME), "utf8")).toContain("extends EditorPlugin");
  });
});
