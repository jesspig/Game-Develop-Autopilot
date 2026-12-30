import fs from "node:fs";
import path from "node:path";

import { OWNED_FILES_MANIFEST, addonDir, resolveProjects } from "../lib/config";
import { errorMessage } from "../lib/cmake";
import { lstatOrNull, readOwnedFilesManifest, removeOwnedFile, type OwnedFilesManifest } from "../lib/owned-files";

function warnUnownedEntries(addonDir: string, ownedFiles: ReadonlySet<string>): boolean {
  try {
    for (const entry of fs.readdirSync(addonDir, { withFileTypes: true })) {
      if (entry.name === OWNED_FILES_MANIFEST || ownedFiles.has(entry.name)) continue;
      const kind = entry.isSymbolicLink() ? "symlink" : entry.isDirectory() ? "directory" : "file";
      console.log(`  [WARN] preserved unowned addon entry (${kind}): ${entry.name}`);
    }
    return true;
  } catch (error) {
    console.log(`  [WARN] could not inspect addon entries ${addonDir}: ${errorMessage(error)}`);
    return false;
  }
}

export function cleanTargets(projects: readonly string[]): number {
  let failures = 0;
  for (const projectDir of projects) {
    const godotCache = path.join(projectDir, ".godot");
    try {
      const godotStat = lstatOrNull(godotCache);
      if (godotStat !== null) {
        if (godotStat.isDirectory() && !godotStat.isSymbolicLink()) {
          console.log(`[CLEAN] Removing ${godotCache}...`);
          fs.rmSync(godotCache, { recursive: true, force: true });
        } else {
          console.log(`  [WARN] preserved symlinked or non-directory Godot cache: ${godotCache}`);
          failures += 1;
        }
      }
    } catch (error) {
      console.log(`  [WARN] could not remove Godot cache ${godotCache}: ${errorMessage(error)}`);
      failures += 1;
    }
    const targetAddon = addonDir(projectDir);
    const targetStat = lstatOrNull(targetAddon);
    if (targetStat === null) continue;
    if (!targetStat.isDirectory()) {
      console.log(`  [WARN] preserved non-directory addon path: ${targetAddon}`);
      failures += 1;
      continue;
    }

    let manifest: OwnedFilesManifest | null;
    try {
      manifest = readOwnedFilesManifest(targetAddon);
    } catch (error) {
      console.log(`  [WARN] ${errorMessage(error)}; preserving all addon files`);
      if (!warnUnownedEntries(targetAddon, new Set())) failures += 1;
      failures += 1;
      continue;
    }
    if (manifest === null) {
      console.log(`  [WARN] no owned-files manifest in ${targetAddon}; preserving all addon files`);
      if (!warnUnownedEntries(targetAddon, new Set())) failures += 1;
      continue;
    }

    let projectFailed = false;
    for (const relativePath of manifest.files) {
      try {
        const removal = removeOwnedFile(targetAddon, relativePath);
        if (removal === "removed") {
          console.log(`  removed owned ${relativePath}`);
        } else if (removal === "not-file") {
          console.log(`  [WARN] preserved non-file owned path: ${relativePath}`);
          projectFailed = true;
        }
      } catch (error) {
        console.log(`  [WARN] could not remove owned file ${relativePath}: ${errorMessage(error)}`);
        projectFailed = true;
      }
    }
    if (projectFailed) {
      failures += 1;
      warnUnownedEntries(targetAddon, new Set(manifest.files));
      continue;
    }

    const manifestPath = path.join(targetAddon, OWNED_FILES_MANIFEST);
    try {
      if (lstatOrNull(manifestPath) !== null) fs.unlinkSync(manifestPath);
    } catch (error) {
      console.log(`  [WARN] could not remove owned manifest: ${errorMessage(error)}`);
      failures += 1;
    }
    if (!warnUnownedEntries(targetAddon, new Set(manifest.files))) failures += 1;
  }
  return failures === 0 ? 0 : 1;
}

export function runClean(projects: readonly string[]): number {
  let targets: string[];
  try {
    targets = resolveProjects(projects);
  } catch (error) {
    console.log(`[ERROR] ${errorMessage(error)}`);
    return 1;
  }
  const code = cleanTargets(targets);
  if (code === 0) {
    console.log("[DONE] Clean complete.");
  } else {
    console.log("[ERROR] Clean incomplete; some cache or addon files could not be removed.");
  }
  return code;
}
