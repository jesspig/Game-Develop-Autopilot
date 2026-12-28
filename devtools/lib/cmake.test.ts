import fs from "node:fs";
import os from "node:os";
import path from "node:path";

import { describe, expect, spyOn, test } from "bun:test";

import { run } from "./cmake";

describe("cmake tee runner", () => {
  test("pumps stderr to stderr and writes every byte to the tee log", async () => {
    const dir = fs.mkdtempSync(path.join(os.tmpdir(), "gda-cmake-pump-"));
    const logPath = path.join(dir, "build.log");
    const stdoutChunks: string[] = [];
    const stderrChunks: string[] = [];
    const asText = (chunk: unknown): string =>
      typeof chunk === "string" ? chunk : Buffer.from(chunk as Uint8Array).toString("utf8");
    const outSpy = spyOn(process.stdout, "write").mockImplementation((chunk: unknown) => {
      stdoutChunks.push(asText(chunk));
      return true;
    });
    const errSpy = spyOn(process.stderr, "write").mockImplementation((chunk: unknown) => {
      stderrChunks.push(asText(chunk));
      return true;
    });
    try {
      const script = [
        "const out = 'O'.repeat(100000);",
        "const err = 'E'.repeat(100000);",
        "for (let i = 0; i < 20; i++) { process.stdout.write(out); process.stderr.write(err); }",
      ].join("; ");
      expect(await run(["bun", "-e", script], { logPath })).toBe(true);
    } finally {
      outSpy.mockRestore();
      errSpy.mockRestore();
    }
    const stdout = stdoutChunks.join("");
    const stderr = stderrChunks.join("");
    expect(stderr.includes("E".repeat(1000))).toBe(true);
    expect(stdout.includes("E".repeat(1000))).toBe(false);
    expect(stdout.includes("O".repeat(1000))).toBe(true);
    const log = fs.readFileSync(logPath, "utf8").split("\n").slice(1).join("\n");
    expect(log.split("O").length - 1).toBe(2000000);
    expect(log.split("E").length - 1).toBe(2000000);
    expect(log).toContain("[exit 0]");
    fs.rmSync(dir, { recursive: true, force: true });
  });
});
