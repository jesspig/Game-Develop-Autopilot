import { describe, expect, test } from "bun:test";
import fs from "node:fs";
import os from "node:os";
import path from "node:path";

const ROOT = path.resolve(import.meta.dir, "..");
const EMBED = path.join(ROOT, "tools/embed_skills.ts");
const SECRET = "SECRET_OUTSIDE_MARKER_549_551";

function makeSkill(dir: string, index: number): void {
  const name = "gda-probe-" + String(index);
  fs.mkdirSync(path.join(dir, name, "references"), { recursive: true });
  fs.writeFileSync(
    path.join(dir, name, "SKILL.md"),
    "---\nname: " + name + "\ndescription: \"probe skill " + String(index) + "\"\n---\n\n# Probe\n",
    "utf8",
  );
}

describe("embed_skills symlink containment", () => {
  test("rejects symlinked directories escaping the skills root", () => {
    const temp = fs.mkdtempSync(path.join(os.tmpdir(), "gda-embed-skills-"));
    try {
      const skills = path.join(temp, "skills");
      const outside = path.join(temp, "outside");
      const output = path.join(temp, "generated.h");
      fs.mkdirSync(skills, { recursive: true });
      fs.mkdirSync(outside, { recursive: true });
      for (let i = 0; i < 6; i += 1) makeSkill(skills, i);
      fs.writeFileSync(path.join(outside, "secret.md"), SECRET, "utf8");
      const link = path.join(skills, "gda-probe-0", "references", "escape");
      try {
        fs.symlinkSync(outside, link, "junction");
      } catch {
        return;
      }
      const result = Bun.spawnSync(
        ["bun", EMBED, "--skills", skills, "--output", output],
        { cwd: ROOT },
      );
      expect(result.exitCode).not.toBe(0);
      expect(result.stderr.toString()).toContain("符号链接");
      expect(fs.existsSync(output)).toBe(false);
    } finally {
      fs.rmSync(temp, { recursive: true, force: true });
    }
  });
});

describe("embed_skills NUL byte rejection", () => {
  test("rejects NUL bytes in embedded reference bodies", () => {
    const temp = fs.mkdtempSync(path.join(os.tmpdir(), "gda-embed-nul-"));
    try {
      const skills = path.join(temp, "skills");
      const output = path.join(temp, "generated.h");
      fs.mkdirSync(skills, { recursive: true });
      for (let i = 0; i < 6; i += 1) makeSkill(skills, i);
      fs.writeFileSync(path.join(skills, "gda-probe-0", "references", "bad.md"), "before\0after", "utf8");
      const result = Bun.spawnSync(["bun", EMBED, "--skills", skills, "--output", output], { cwd: ROOT });
      expect(result.exitCode).not.toBe(0);
      expect(result.stderr.toString()).toContain("NUL");
      expect(fs.existsSync(output)).toBe(false);
    } finally {
      fs.rmSync(temp, { recursive: true, force: true });
    }
  });

  test("rejects NUL bytes in skill descriptions", () => {
    const temp = fs.mkdtempSync(path.join(os.tmpdir(), "gda-embed-nul-desc-"));
    try {
      const skills = path.join(temp, "skills");
      const output = path.join(temp, "generated.h");
      fs.mkdirSync(skills, { recursive: true });
      for (let i = 0; i < 6; i += 1) makeSkill(skills, i);
      fs.writeFileSync(
        path.join(skills, "gda-probe-0", "SKILL.md"),
        "---\nname: gda-probe-0\ndescription: \"probe\0skill\"\n---\n\n# Probe\n",
        "utf8",
      );
      const result = Bun.spawnSync(["bun", EMBED, "--skills", skills, "--output", output], { cwd: ROOT });
      expect(result.exitCode).not.toBe(0);
      expect(result.stderr.toString()).toContain("NUL");
      expect(fs.existsSync(output)).toBe(false);
    } finally {
      fs.rmSync(temp, { recursive: true, force: true });
    }
  });
});
