import { buildPreset, configure } from "../lib/cmake";

export type BuildOptions = {
  release: boolean;
  debug: boolean;
  all?: boolean;
  targets?: string[];
};

const DEFAULT_TARGETS = ["game-develop-autopilot", "gda_cli"];

export async function runBuild(options: BuildOptions): Promise<number> {
  if (options.release && options.debug) {
    console.log("[ERROR] Cannot specify both --release and --debug");
    return 1;
  }
  if (options.all && (options.targets?.length ?? 0) > 0) {
    console.log("[ERROR] Cannot combine --all with --target");
    return 1;
  }
  if ((options.targets ?? []).some((target) => target.trim() === "")) {
    console.log("[ERROR] --target requires a non-empty target name");
    return 1;
  }

  const preset = options.release ? "release" : "debug";
  const config = options.release ? "Release" : "Debug";

  console.log(`[BUILD] Config=${config}`);
  if (!(await configure(preset))) return 1;
  const targets = options.all ? [] : (options.targets ?? DEFAULT_TARGETS);
  if (targets.length === 0) {
    if (!(await buildPreset(preset))) return 1;
  } else {
    for (const target of targets) {
      console.log(`[BUILD] Target=${target}`);
      if (!(await buildPreset(preset, target))) return 1;
    }
  }

  console.log("\n[DONE] Build complete.");
  return 0;
}
