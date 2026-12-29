import fs from "node:fs";
import os from "node:os";
import path from "node:path";

export const GDEXTENSION_NAME = "game-develop-autopilot.gdextension";

export const GDEXTENSION_CONTENT = [
  "[configuration]",
  'entry_symbol = "GDExtensionEntryPoint"',
  'compatibility_minimum = "4.7"',
  "",
  "[plugin]",
  'name = "Game Develop Autopilot"',
  'script = "gda_editor_plugin.gd"',
  "",
  "[libraries]",
  'windows.debug.x86_64 = "res://addons/game-develop-autopilot/game-develop-autopilot.dll"',
  'windows.release.x86_64 = "res://addons/game-develop-autopilot/game-develop-autopilot.dll"',
  'linux.debug.x86_64 = "res://addons/game-develop-autopilot/libgame-develop-autopilot.so"',
  'linux.release.x86_64 = "res://addons/game-develop-autopilot/libgame-develop-autopilot.so"',
  'macos.debug.universal = "res://addons/game-develop-autopilot/libgame-develop-autopilot.dylib"',
  'macos.release.universal = "res://addons/game-develop-autopilot/libgame-develop-autopilot.dylib"',
  "",
].join("\n");

export const EDITOR_PLUGIN_SCRIPT_NAME = "gda_editor_plugin.gd";

export const EDITOR_PLUGIN_SCRIPT_CONTENT = ["@tool", "extends EditorPlugin", ""].join("\n");

export function generateGdextension(targetAddonDir: string): void {
  fs.mkdirSync(targetAddonDir, { recursive: true });
  const content = GDEXTENSION_CONTENT.replace(/\n/g, os.EOL);
  fs.writeFileSync(path.join(targetAddonDir, GDEXTENSION_NAME), content, "utf8");
  console.log(`  ${GDEXTENSION_NAME}  (generated)`);
  fs.writeFileSync(
    path.join(targetAddonDir, EDITOR_PLUGIN_SCRIPT_NAME),
    EDITOR_PLUGIN_SCRIPT_CONTENT.replace(/\n/g, os.EOL),
    "utf8",
  );
  console.log(`  ${EDITOR_PLUGIN_SCRIPT_NAME}  (generated)`);
}

function stripConfigComment(line: string): string {
  let quoted = false;
  let escaped = false;
  for (let index = 0; index < line.length; index += 1) {
    const ch = line[index] ?? "";
    if (escaped) {
      escaped = false;
      continue;
    }
    if (quoted && ch === "\\") {
      escaped = true;
      continue;
    }
    if (ch === '"') {
      quoted = !quoted;
      continue;
    }
    if (!quoted && ch === ";") return line.slice(0, index);
  }
  return line;
}

function stripQuotes(value: string): string {
  if (value.length >= 2 && value.startsWith('"') && value.endsWith('"')) {
    return value.slice(1, -1).replace(/\\"/g, '"');
  }
  return value;
}

export type GdextensionLibrary = {
  key: string;
  path: string;
};

export function libraries(text: string): GdextensionLibrary[] {
  const entries: GdextensionLibrary[] = [];
  let inLibraries = false;
  for (const line of text.split(/\r?\n/)) {
    const stripped = stripConfigComment(line).trim();
    if (stripped.startsWith("[")) {
      inLibraries = stripped === "[libraries]";
      continue;
    }
    if (!inLibraries || !stripped.includes("=")) continue;
    const equals = stripped.indexOf("=");
    entries.push({
      key: stripped.slice(0, equals).trim(),
      path: stripQuotes(stripped.slice(equals + 1).trim()),
    });
  }
  return entries;
}

export function librariesEntries(text: string): string[] {
  return libraries(text).map((entry) => entry.path);
}
