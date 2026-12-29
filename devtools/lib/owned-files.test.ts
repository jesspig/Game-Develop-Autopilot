import fs from "node:fs";
import path from "node:path";

import { describe, expect, test } from "bun:test";
import { addonFixture, writeText } from "./addon-fixture";

import { OWNED_FILES_MANIFEST } from "./config";
import {
  isSafeOwnedPath,
  ownedFilePath,
  prepareOwnedFile,
  readOwnedFilesManifest,
  writeOwnedFilesManifest,
} from "./owned-files";

const { makeTempDir } = addonFixture();

describe("prepareOwnedFile", () => {
  test("removes a POSIX symlink leaf without touching its target", () => {
    if (process.platform === "win32") return;
    const root = makeTempDir("gda-owned-symlink-leaf-");
    const staging = path.join(root, "staging");
    const outside = path.join(root, "outside.txt");
    writeText(outside, "outside-data");
    fs.mkdirSync(staging, { recursive: true });
    fs.symlinkSync(outside, path.join(staging, "owned.cs"), "file");

    const target = prepareOwnedFile(staging, "owned.cs");
    writeText(target, "new-data");

    expect(fs.lstatSync(target).isFile()).toBe(true);
    expect(fs.readFileSync(target, "utf8")).toBe("new-data");
    expect(fs.readFileSync(outside, "utf8")).toBe("outside-data");
  });

  test("rejects a POSIX symlink parent directory", () => {
    if (process.platform === "win32") return;
    const root = makeTempDir("gda-owned-symlink-parent-");
    const staging = path.join(root, "staging");
    const outside = path.join(root, "outside");
    writeText(path.join(outside, "secret.txt"), "outside-data");
    fs.mkdirSync(staging, { recursive: true });
    fs.symlinkSync(outside, path.join(staging, "linked"), "dir");

    expect(() => prepareOwnedFile(staging, "linked/owned.cs")).toThrow("unsafe parent path");
    expect(fs.readFileSync(path.join(outside, "secret.txt"), "utf8")).toBe("outside-data");
    expect(fs.existsSync(path.join(outside, "owned.cs"))).toBe(false);
  });

  test("removes a Windows junction leaf without touching its target", () => {
    if (process.platform !== "win32") return;
    const root = makeTempDir("gda-owned-junction-leaf-");
    const staging = path.join(root, "staging");
    const outside = path.join(root, "outside");
    writeText(path.join(outside, "secret.txt"), "outside-data");
    fs.mkdirSync(staging, { recursive: true });
    fs.symlinkSync(outside, path.join(staging, "owned.dll"), "junction");

    const target = prepareOwnedFile(staging, "owned.dll");
    writeText(target, "new-data");

    expect(fs.lstatSync(target).isFile()).toBe(true);
    expect(fs.readFileSync(target, "utf8")).toBe("new-data");
    expect(fs.readFileSync(path.join(outside, "secret.txt"), "utf8")).toBe("outside-data");
    expect(fs.existsSync(path.join(outside, "owned.dll"))).toBe(false);
  });

  test("rejects a Windows junction parent directory", () => {
    if (process.platform !== "win32") return;
    const root = makeTempDir("gda-owned-junction-parent-");
    const staging = path.join(root, "staging");
    const outside = path.join(root, "outside");
    writeText(path.join(outside, "secret.txt"), "outside-data");
    fs.mkdirSync(staging, { recursive: true });
    fs.symlinkSync(outside, path.join(staging, "linked"), "junction");

    expect(() => prepareOwnedFile(staging, "linked/owned.cs")).toThrow("unsafe parent path");
    expect(fs.readFileSync(path.join(outside, "secret.txt"), "utf8")).toBe("outside-data");
    expect(fs.existsSync(path.join(outside, "owned.cs"))).toBe(false);
  });

  test("removes a non-file staging leaf before writing", () => {
    const root = makeTempDir("gda-owned-directory-leaf-");
    const staging = path.join(root, "staging");
    writeText(path.join(staging, "owned.cs", "stale.txt"), "stale-data");

    const target = prepareOwnedFile(staging, "owned.cs");
    writeText(target, "new-data");

    expect(fs.lstatSync(target).isFile()).toBe(true);
    expect(fs.readFileSync(target, "utf8")).toBe("new-data");
  });
});

describe("owned-files Win32 aliasing and ancestor safety", () => {
  test("rejects trailing dots/spaces and reserved device basenames", () => {
    for (const bad of [
      "BridgeCall.cs.", "BridgeCall.cs ", "dir./a.cs", "dir /a.cs",
      "NUL", "nul.txt", "CON.cs", "AUX", "PRN.log", "COM1", "com9.cs", "LPT1", "lpt9.txt", "dir/CON.cs",
    ]) {
      expect(isSafeOwnedPath(bad), bad).toBe(false);
    }
    for (const good of ["BridgeCall.cs", "dir/a.cs", "NULified.cs", "COM10.cs", "CONDUCTOR.cs"]) {
      expect(isSafeOwnedPath(good), good).toBe(true);
    }
    const root = makeTempDir("gda-owned-win32-");
    expect(() => prepareOwnedFile(root, "NUL")).toThrow("unsafe file path");
    writeText(path.join(root, OWNED_FILES_MANIFEST), JSON.stringify({
      schema: 1, version: "0.0.0", files: ["BridgeCall.cs", "BridgeCall.cs."],
    }));
    expect(() => readOwnedFilesManifest(root)).toThrow("unsafe file path");
  });

  test("compares manifest name and duplicate entries case-insensitively", () => {
    const root = makeTempDir("gda-owned-case-");
    writeText(path.join(root, ".GDA-OWNED-FILES.JSON"), JSON.stringify({
      schema: 1, version: "0.0.0", files: ["BridgeCall.cs"],
    }));
    expect(() => readOwnedFilesManifest(root)).toThrow("unsafe file path");
    const duplicates = makeTempDir("gda-owned-dup-");
    writeText(path.join(duplicates, OWNED_FILES_MANIFEST), JSON.stringify({
      schema: 1, version: "0.0.0", files: ["BridgeCall.cs", "bridgecall.cs"],
    }));
    expect(() => readOwnedFilesManifest(duplicates)).toThrow("duplicate file path");
    expect(() => writeOwnedFilesManifest(duplicates, ["BridgeCall.cs", "bridgecall.cs"], "0.0.0"))
      .toThrow("duplicate file path");
  });

  test("rejects a symlinked ancestor above addonDir up to the project root", () => {
    const root = makeTempDir("gda-owned-ancestor-");
    const project = path.join(root, "project");
    const outside = path.join(root, "outside");
    writeText(path.join(outside, "secret.txt"), "outside-data");
    fs.mkdirSync(project, { recursive: true });
    fs.symlinkSync(outside, path.join(project, "addons"), process.platform === "win32" ? "junction" : "dir");
    const addon = path.join(project, "addons", "game-develop-autopilot");

    expect(() => prepareOwnedFile(addon, "owned.cs")).toThrow("unsafe parent path");
    expect(() => ownedFilePath(addon, "secret.txt")).toThrow("unsafe parent path");
    expect(() => writeOwnedFilesManifest(addon, ["owned.cs"], "0.0.0")).toThrow("unsafe parent path");
    expect(() => readOwnedFilesManifest(addon)).toThrow("unsafe parent path");
    expect(fs.readFileSync(path.join(outside, "secret.txt"), "utf8")).toBe("outside-data");
    expect(fs.existsSync(path.join(outside, "owned.cs"))).toBe(false);
    expect(fs.existsSync(path.join(outside, OWNED_FILES_MANIFEST))).toBe(false);
  });
});

