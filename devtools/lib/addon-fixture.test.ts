import fs from "node:fs";
import { afterEach, describe, expect, spyOn, test } from "bun:test";
import { addonFixture } from "./addon-fixture";

describe("addonFixture cleanup resilience", () => {
  let failingDir = "";
  let siblingDir = "";
  let restoreSpy: (() => void) | null = null;
  const { makeTempDir } = addonFixture();

  test("arms an EBUSY failure on the first temp dir during teardown", () => {
    failingDir = makeTempDir("gda-fixture-fail-");
    siblingDir = makeTempDir("gda-fixture-ok-");
    const realRemove = fs.rmSync;
    const spy = spyOn(fs, "rmSync").mockImplementation((target, options) => {
      if (target === failingDir) throw new Error("EBUSY: simulated");
      realRemove(target, options);
    });
    restoreSpy = () => spy.mockRestore();
  });

  afterEach(() => {
    if (restoreSpy === null) return;
    restoreSpy();
    restoreSpy = null;
    expect(fs.existsSync(siblingDir), "remaining temp dir must still be cleaned").toBe(false);
    expect(fs.existsSync(failingDir), "failed dir must remain tracked for retry").toBe(true);
    fs.rmSync(failingDir, { recursive: true, force: true });
  });
});
