import fs from "node:fs";
import os from "node:os";
import path from "node:path";

import { ROOT, decodeUtf8Strict, isDirectory, readBytes, relOf, toPosix, walkFiles } from "./guard_support";

type Violation = { file: string; line: number; rule: string; message: string };

const MAX_AGENTS_CHARS = 1400;
const MAX_FILE_TOKENS = 2000;
const MAX_TREE_TOKENS = 12000;
const REQUIRED_AGENT_POINTER = "agent_text_guard";

const BANNED: Array<{ rule: string; pattern: RegExp; message: string }> = [
  { rule: "version-literal", pattern: /(?<![\d.])\d+\.\d+\.\d+(?![\d.])/g, message: "agent-facing text must not pin a literal version; read VERSION or the CLI instead" },
  { rule: "git-ref-pin", pattern: /github:jesspig\/Game-Develop-Autopilot#[^\s"')]+/g, message: "agent-facing text must not pin a Git ref" },
  { rule: "port-9527", pattern: /\b9527\b/g, message: "the retired fixed port must not appear in agent-facing text; connection targets are discovered at runtime" },
  { rule: "drift-count", pattern: /\b252\b|\b253\b|\b325\b/g, message: "tool and alias counts drift; discover them at runtime instead of writing numbers" },
  { rule: "drift-version", pattern: /0\.[46]\.\d/g, message: "version windows drift; describe current behaviour instead of a version window" },
  { rule: "retired-command", pattern: /\bgda\s+(serve|api)\b/gi, message: "the retired serve/api command faces were removed; use the composed CLI surface" },
  { rule: "retired-env-var", pattern: /\bGDA_PORT\b|\bGDA_HOST\b/g, message: "the retired endpoint environment variables must not appear; connection discovery is runtime-driven" },
];

const TEMPLATE_HEADINGS: Array<{ rel: string; headings: string[] }> = [
  { rel: ".agents/skills/gda-composed-e2e/assets/coverage-report.template.md", headings: ["通过", "失败", "未覆盖", "缺口"] },
  { rel: ".agents/skills/gda-jam-maintenance/assets/task-brief.template.md", headings: ["目标", "验收", "非目标", "已知风险与恢复"] },
];

function readText(root: string, file: string): string | null {
  try {
    return decodeUtf8Strict(readBytes(file));
  } catch {
    return null;
  }
}

function rel(root: string, file: string): string {
  return toPosix(path.relative(root, file));
}

function lineOf(text: string, index: number): number {
  return text.slice(0, index).split("\n").length;
}

function parseFrontmatter(content: string, label: string): { name: string; description: string } | null {
  if (content.startsWith("\uFEFF")) throw new Error(`${label}: UTF-8 BOM is not allowed`);
  const lines = content.split(/\r?\n/);
  if (lines[0] !== "---") throw new Error(`${label}: first line must be ---`);
  const end = lines.indexOf("---", 1);
  if (end === -1) throw new Error(`${label}: frontmatter is not closed`);
  const fields = new Map<string, string>();
  for (const line of lines.slice(1, end)) {
    if (line.trim() === "") throw new Error(`${label}: blank line inside frontmatter`);
    const sep = line.indexOf(":");
    if (sep === -1) throw new Error(`${label}: frontmatter line has no key: ${line}`);
    const key = line.slice(0, sep).trim();
    const value = line.slice(sep + 1).trim();
    if (fields.has(key)) throw new Error(`${label}: duplicate frontmatter key ${key}`);
    fields.set(key, value);
  }
  for (const key of fields.keys()) {
    if (key !== "name" && key !== "description") throw new Error(`${label}: unexpected frontmatter key ${key}`);
  }
  const name = fields.get("name");
  const description = fields.get("description");
  if (name === undefined || description === undefined) throw new Error(`${label}: frontmatter needs name and description`);
  if (!/^[a-z0-9]+(-[a-z0-9]+)*$/.test(name)) throw new Error(`${label}: invalid skill name ${name}`);
  if (!(description.startsWith("\"") && description.endsWith("\"")) || description.length < 3) {
    throw new Error(`${label}: description must be a non-empty double-quoted string`);
  }
  if (description.length > 1026) throw new Error(`${label}: description exceeds 1024 characters`);
  return { name, description };
}

function checkBanned(file: string, content: string, violations: Violation[]): void {
  for (const banned of BANNED) {
    banned.pattern.lastIndex = 0;
    let match: RegExpExecArray | null;
    while ((match = banned.pattern.exec(content)) !== null) {
      violations.push({ file, line: lineOf(content, match.index), rule: banned.rule, message: banned.message });
    }
  }
}

function checkAgentsMd(root: string, violations: Violation[]): void {
  const file = path.join(root, "AGENTS.md");
  const fileLabel = "AGENTS.md";
  if (!fs.existsSync(file)) {
    violations.push({ file: fileLabel, line: 1, rule: "agents-missing", message: "AGENTS.md is missing" });
    return;
  }
  const content = readText(root, file);
  if (content === null) {
    violations.push({ file: fileLabel, line: 1, rule: "agents-read", message: "AGENTS.md is not readable UTF-8" });
    return;
  }
  const chars = content.replace(/\r\n/g, "\n").length;
  if (chars > MAX_AGENTS_CHARS) {
    violations.push({ file: fileLabel, line: 1, rule: "agents-budget", message: `AGENTS.md has ${chars} chars, exceeding the ${MAX_AGENTS_CHARS} budget; codified rules belong in guards/tests, not prose` });
  }
  if (!content.includes(REQUIRED_AGENT_POINTER)) {
    violations.push({ file: fileLabel, line: 1, rule: "agents-pointer-missing", message: `AGENTS.md must point to the enforcement map (${REQUIRED_AGENT_POINTER})` });
  }
  checkBanned(fileLabel, content, violations);
}

function markdownLinks(content: string): Array<[number, string]> {
  const links: Array<[number, string]> = [];
  for (const match of content.matchAll(/\[[^\]\n]*\]\(/g)) {
    let cursor = match.index + match[0].length;
    let target = "";
    if (content[cursor] === "<") {
      const end = content.indexOf(">", cursor + 1);
      if (end === -1) continue;
      target = content.slice(cursor + 1, end).trim();
      cursor = end + 1;
    } else {
      let depth = 1;
      while (cursor < content.length && depth > 0) {
        const ch = content[cursor];
        if (ch === "\n") break;
        if (ch === "\\" && cursor + 1 < content.length) {
          target += content.slice(cursor, cursor + 2);
          cursor += 2;
          continue;
        }
        if (ch === "(") depth += 1;
        else if (ch === ")") {
          depth -= 1;
          if (depth === 0) break;
        }
        target += ch;
        cursor += 1;
      }
      if (depth !== 0) continue;
      target = target.trim();
    }
    if (content[cursor] !== ")") continue;
    links.push([lineOf(content, match.index ?? 0), target]);
  }
  return links;
}

function checkLinks(root: string, bookDir: string, file: string, content: string, violations: Violation[]): void {
  const label = rel(root, file);
  const sourceRel = toPosix(path.relative(bookDir, file));
  const sourceIsReference = sourceRel.startsWith("references/") && sourceRel.endsWith(".md");
  for (const [lineno, target] of markdownLinks(content)) {
    if (/^(?:[a-z][a-z0-9+.-]*:|#)/i.test(target)) continue;
    let clean = target.replace(/#.*$/, "");
    if (clean === "") continue;
    try {
      clean = decodeURIComponent(clean);
    } catch {}
    const resolved = path.resolve(path.dirname(file), clean);
    const insideBook = resolved === bookDir || resolved.startsWith(bookDir + path.sep);
    if (!insideBook) {
      violations.push({ file: label, line: lineno, rule: "cross-tree-reference", message: `link escapes its own skill book: ${target}` });
      continue;
    }
    if (!fs.existsSync(resolved)) {
      violations.push({ file: label, line: lineno, rule: "broken-link", message: "link target does not exist: " + target });
      continue;
    }
    const targetRel = toPosix(path.relative(bookDir, resolved));
    if (sourceIsReference && targetRel.startsWith("references/") && targetRel.endsWith(".md")) {
      violations.push({ file: label, line: lineno, rule: "reference-to-reference", message: "references must not link to other references: " + target });
    }
  }
}

function checkAgentsSkills(root: string, violations: Violation[]): void {
  const skillsRoot = path.join(root, ".agents", "skills");
  if (!isDirectory(skillsRoot)) {
    violations.push({ file: ".agents/skills", line: 1, rule: "skills-missing", message: ".agents/skills directory is missing" });
    return;
  }
  let totalTokens = 0;
  const books = fs.readdirSync(skillsRoot, { withFileTypes: true }).filter((e) => e.isDirectory()).map((e) => e.name).sort();
  if (books.length === 0) {
    violations.push({ file: ".agents/skills", line: 1, rule: "skills-empty", message: ".agents/skills contains no books" });
  }
  for (const book of books) {
    const bookDir = path.join(skillsRoot, book);
    const skillFile = path.join(bookDir, "SKILL.md");
    if (!fs.existsSync(skillFile)) {
      violations.push({ file: rel(root, bookDir), line: 1, rule: "missing-skill", message: `missing ${book}/SKILL.md` });
    }
    const referenceFiles: string[] = [];
    let skillContent: string | null = null;
    for (const file of walkFiles(bookDir)) {
      const relative = toPosix(path.relative(bookDir, file));
      const parts = relative.split("/");
      const okLayout = relative === "SKILL.md"
        || (parts.length >= 2 && parts[0] === "references" && relative.endsWith(".md"))
        || (parts.length >= 2 && parts[0] === "assets" && relative.endsWith(".md"));
      if (!okLayout) {
        violations.push({ file: rel(root, file), line: 1, rule: "unexpected-file", message: "a book may only contain SKILL.md, references/*.md and assets/*.md" });
        continue;
      }
      const content = readText(root, file);
      if (content === null) {
        violations.push({ file: rel(root, file), line: 1, rule: "read-error", message: "file is not readable UTF-8" });
        continue;
      }
      const tokens = content.split(/\s+/).filter((t) => t.length > 0).length;
      totalTokens += tokens;
      if (tokens > MAX_FILE_TOKENS) {
        violations.push({ file: rel(root, file), line: 1, rule: "budget-file", message: `${tokens} load tokens exceed the per-file limit of ${MAX_FILE_TOKENS}` });
      }
      checkBanned(rel(root, file), content, violations);
      checkLinks(root, bookDir, file, content, violations);
      if (parts[0] === "references" && relative.endsWith(".md")) {
        referenceFiles.push(relative);
        if (/^[0-9]/.test(parts[parts.length - 1])) {
          violations.push({ file: rel(root, file), line: 1, rule: "reference-numeric-name", message: "reference file names must not start with a digit: " + relative });
        }
      }
      if (relative === "SKILL.md") {
        skillContent = content;
        let frontmatter: { name: string; description: string } | null = null;
        try {
          frontmatter = parseFrontmatter(content, rel(root, file));
        } catch (error) {
          violations.push({ file: rel(root, file), line: 1, rule: "frontmatter", message: error instanceof Error ? error.message : String(error) });
        }
        if (frontmatter !== null && frontmatter.name !== book) {
          violations.push({ file: rel(root, file), line: 2, rule: "name-mismatch", message: `frontmatter name ${frontmatter.name} does not match directory ${book}` });
        }
      }
    }
    if (skillContent !== null) {
      const linked = new Set<string>();
      for (const [, target] of markdownLinks(skillContent)) {
        if (/^(?:[a-z][a-z0-9+.-]*:|#)/i.test(target)) continue;
        let clean = target.replace(/#.*$/, "");
        if (clean === "") continue;
        try {
          clean = decodeURIComponent(clean);
        } catch {}
        const resolved = path.resolve(bookDir, clean);
        const targetRel = toPosix(path.relative(bookDir, resolved));
        if (targetRel.startsWith("references/") && targetRel.endsWith(".md")) linked.add(targetRel);
      }
      for (const reference of referenceFiles) {
        if (!linked.has(reference)) {
          violations.push({ file: rel(root, path.join(bookDir, reference)), line: 1, rule: "reference-orphan", message: "SKILL.md must link every references file: " + reference });
        }
      }
    }
  }
  if (totalTokens > MAX_TREE_TOKENS) {
    violations.push({ file: ".agents/skills", line: 1, rule: "budget-total", message: `${totalTokens} load tokens exceed the total limit of ${MAX_TREE_TOKENS}` });
  }
}

function checkTemplateHeadings(root: string, violations: Violation[]): void {
  for (const req of TEMPLATE_HEADINGS) {
    const file = path.join(root, ...req.rel.split("/"));
    const bookDir = path.dirname(path.dirname(file));
    if (!isDirectory(bookDir)) continue;
    if (!fs.existsSync(file)) {
      violations.push({ file: req.rel, line: 1, rule: "template-headings", message: "missing template: " + req.rel });
      continue;
    }
    const content = readText(root, file);
    if (content === null) {
      violations.push({ file: req.rel, line: 1, rule: "read-error", message: "template is not readable UTF-8: " + req.rel });
      continue;
    }
    const headings = new Set<string>();
    for (const line of content.split(/\r?\n/)) {
      const headingMatch = line.match(/^#{1,6}\s+(.*?)\s*$/);
      if (headingMatch !== null) headings.add(headingMatch[1]);
    }
    for (const heading of req.headings) {
      if (!headings.has(heading)) {
        violations.push({ file: req.rel, line: 1, rule: "template-headings", message: "template must contain heading: " + heading });
      }
    }
  }
}

function checkExecuteSync(root: string, violations: Violation[]): void {
  for (const dir of [path.join(root, "src"), path.join(root, "tests")]) {
    if (!isDirectory(dir)) continue;
    for (const file of walkFiles(dir)) {
      if (!file.endsWith(".cpp") && !file.endsWith(".hpp")) continue;
      const content = readText(root, file);
      if (content === null) continue;
      for (const match of content.matchAll(/\bexecute_sync\b/g)) {
        violations.push({ file: rel(root, file), line: lineOf(content, match.index ?? 0), rule: "execute-sync-resurrection", message: "execute_sync was deleted; use CommandQueue submit() or the budgeted entry" });
      }
    }
  }
}

function checkUserSkillsIsolation(root: string, violations: Violation[]): void {
  const skillsDir = path.join(root, "skills");
  if (!isDirectory(skillsDir)) return;
  for (const file of walkFiles(skillsDir)) {
    if (!file.endsWith(".md")) continue;
    const content = readText(root, file);
    if (content === null) continue;
    for (const [lineno, target] of markdownLinks(content)) {
      if (target.includes(".agents/skills")) {
        violations.push({ file: rel(root, file), line: lineno, rule: "cross-tree-reference", message: `user skills must not reference .agents/skills: ${target}` });
      }
    }
  }
}

function scan(root: string): Violation[] {
  const violations: Violation[] = [];
  checkAgentsMd(root, violations);
  checkAgentsSkills(root, violations);
  checkTemplateHeadings(root, violations);
  checkUserSkillsIsolation(root, violations);
  checkExecuteSync(root, violations);
  return violations.sort((a, b) => `${a.file}:${a.line}:${a.rule}`.localeCompare(`${b.file}:${b.line}:${b.rule}`));
}

function writeSample(root: string, relative: string, content: string): void {
  const target = path.join(root, relative);
  fs.mkdirSync(path.dirname(target), { recursive: true });
  fs.writeFileSync(target, content, "utf8");
}

function cleanFixture(): Record<string, string> {
  return {
    "AGENTS.md": "# AGENTS\n\nEnforcement map: agent_text_guard.\n",
    ".agents/skills/gda-demo/SKILL.md": "---\nname: gda-demo\ndescription: \"demo book\"\n---\n\n# Demo\n\nSee [ref.md](references/ref.md).\n",
    ".agents/skills/gda-demo/references/ref.md": "# Ref\n\nSee [tpl](../assets/tpl.md).\n",
    ".agents/skills/gda-demo/assets/tpl.md": "# Template\n",
    "skills/gda-user/SKILL.md": "---\nname: gda-user\ndescription: \"user book\"\n---\n\n# User\n",
    "src/core/ok.cpp": "int ok() { return 1; }\n",
  };
}

function selfTest(): number {
  const cases: Array<{ name: string; mutate: (files: Record<string, string>) => void; expected: string[]; afterWrite?: (root: string) => void }> = [
    { name: "clean", mutate: () => {}, expected: [] },
    {
      name: "name mismatch",
      mutate: (f) => { f[".agents/skills/gda-demo/SKILL.md"] = f[".agents/skills/gda-demo/SKILL.md"].replace("name: gda-demo", "name: skills"); },
      expected: ["name-mismatch"],
    },
    {
      name: "execute_sync resurrection",
      mutate: (f) => { f["src/core/bad.cpp"] = "void f() { queue.execute_sync([]{}); }\n"; },
      expected: ["execute-sync-resurrection"],
    },
    {
      name: "agents over budget",
      mutate: (f) => { f["AGENTS.md"] = "agent_text_guard " + "x".repeat(MAX_AGENTS_CHARS + 1); },
      expected: ["agents-budget"],
    },
    {
      name: "agents missing pointer",
      mutate: (f) => { f["AGENTS.md"] = "# AGENTS\n\nno pointer here\n"; },
      expected: ["agents-pointer-missing"],
    },
    {
      name: "version literal",
      mutate: (f) => { f[".agents/skills/gda-demo/references/ref.md"] = "# Ref\n\npinned 1.2.3\n"; },
      expected: ["version-literal"],
    },
    {
      name: "cross-tree link",
      mutate: (f) => { f[".agents/skills/gda-demo/SKILL.md"] += "\n[x](../../skills/gda-user/SKILL.md)\n"; },
      expected: ["cross-tree-reference"],
    },
    {
      name: "broken link",
      mutate: (f) => { f[".agents/skills/gda-demo/references/ref.md"] = "# Ref\n\n[x](missing.md)\n"; },
      expected: ["broken-link"],
    },
    {
      name: "unexpected file",
      mutate: (f) => { f[".agents/skills/gda-demo/notes.txt"] = "stray\n"; },
      expected: ["unexpected-file"],
    },
    {
      name: "user skill references maintenance tree",
      mutate: (f) => { f["skills/gda-user/SKILL.md"] += "\n[x](../../.agents/skills/gda-demo/SKILL.md)\n"; },
      expected: ["cross-tree-reference"],
    },
    {
      name: "retired port literal",
      mutate: (f) => { f[".agents/skills/gda-demo/references/ref.md"] += "\nport 9527\n"; },
      expected: ["port-9527"],
    },
    {
      name: "drift count",
      mutate: (f) => { f[".agents/skills/gda-demo/references/ref.md"] += "\ncount 253\n"; },
      expected: ["drift-count"],
    },
    {
      name: "drift version window",
      mutate: (f) => { f[".agents/skills/gda-demo/references/ref.md"] += "\nsince 0.4.1\n"; },
      expected: ["drift-version", "version-literal"],
    },
    {
      name: "retired command",
      mutate: (f) => { f[".agents/skills/gda-demo/references/ref.md"] += "\ngda serve\ngda api\n"; },
      expected: ["retired-command"],
    },
    {
      name: "retired env var",
      mutate: (f) => { f[".agents/skills/gda-demo/references/ref.md"] += "\nGDA_PORT=1\n"; },
      expected: ["retired-env-var"],
    },
    {
      name: "reference orphan",
      mutate: (f) => { f[".agents/skills/gda-demo/SKILL.md"] = f[".agents/skills/gda-demo/SKILL.md"].replace("See [ref.md](references/ref.md).\n", "See nothing.\n"); },
      expected: ["reference-orphan"],
    },
    {
      name: "reference to reference",
      mutate: (f) => {
        f[".agents/skills/gda-demo/references/other.md"] = "# Other\n";
        f[".agents/skills/gda-demo/SKILL.md"] += "\n[other](references/other.md)\n";
        f[".agents/skills/gda-demo/references/ref.md"] = "# Ref\n\nSee [other](other.md).\n";
      },
      expected: ["reference-to-reference"],
    },
    {
      name: "reference numeric name",
      mutate: (f) => {
        f[".agents/skills/gda-demo/references/01-numeric.md"] = "# Numeric\n";
        f[".agents/skills/gda-demo/SKILL.md"] += "\n[num](references/01-numeric.md)\n";
      },
      expected: ["reference-numeric-name"],
    },
    {
      name: "coverage template missing heading",
      mutate: (f) => {
        f[".agents/skills/gda-composed-e2e/SKILL.md"] = "---\nname: gda-composed-e2e\ndescription: \"demo\"\n---\n\n# Demo\n";
        f[".agents/skills/gda-composed-e2e/assets/coverage-report.template.md"] = "# T\n\n## 通过\n\n## 失败\n\n## 未覆盖\n";
      },
      expected: ["template-headings"],
    },
    {
      name: "task brief template missing heading",
      mutate: (f) => {
        f[".agents/skills/gda-jam-maintenance/SKILL.md"] = "---\nname: gda-jam-maintenance\ndescription: \"demo\"\n---\n\n# Demo\n";
        f[".agents/skills/gda-jam-maintenance/assets/task-brief.template.md"] = "# T\n\n## 目标\n\n## 验收\n\n## 已知风险与恢复\n";
      },
      expected: ["template-headings"],
    },
    {
      name: "missing SKILL.md still checks other book files",
      mutate: (f) => {
        delete f[".agents/skills/gda-demo/SKILL.md"];
        f[".agents/skills/gda-demo/references/ref.md"] = "# Ref\n\nport 9527\n";
      },
      expected: ["missing-skill", "port-9527"],
    },
    {
      name: "unreadable template is reported",
      mutate: () => {},
      afterWrite: (root) => {
        const book = path.join(root, ".agents/skills/gda-composed-e2e");
        const template = path.join(book, "assets/coverage-report.template.md");
        fs.mkdirSync(path.dirname(template), { recursive: true });
        fs.writeFileSync(path.join(book, "SKILL.md"), "---\nname: gda-composed-e2e\ndescription: \"demo\"\n---\n\n# Demo\n");
        fs.writeFileSync(template, Buffer.from([0xff, 0xfe]));
      },
      expected: ["read-error"],
    },
    {
      name: "angle bracket link with spaces",
      mutate: (f) => {
        f[".agents/skills/gda-demo/references/my ref.md"] = "# My Ref\n";
        f[".agents/skills/gda-demo/SKILL.md"] += "\n[my ref](<references/my ref.md>)\n";
      },
      expected: [],
    },
  ];
  for (const testCase of cases) {
    const root = fs.mkdtempSync(path.join(os.tmpdir(), "gda-agent-text-"));
    try {
      const files = cleanFixture();
      testCase.mutate(files);
      for (const [relative, content] of Object.entries(files)) writeSample(root, relative, content);
      testCase.afterWrite?.(root);
      const actual = [...new Set(scan(root).map((v) => v.rule))].sort();
      const expected = [...testCase.expected].sort();
      if (JSON.stringify(actual) !== JSON.stringify(expected)) {
        process.stderr.write(`agent-text-guard self-test FAIL ${testCase.name}: ${JSON.stringify(actual)} != ${JSON.stringify(expected)}\n`);
        return 1;
      }
      process.stdout.write(`agent-text-guard self-test OK: ${testCase.name}\n`);
    } finally {
      fs.rmSync(root, { recursive: true, force: true });
    }
  }
  process.stdout.write("agent-text-guard self-test OK\n");
  return 0;
}

function main(): number {
  const args = process.argv.slice(2);
  if (args.includes("--self-test")) return selfTest();
  let root = ROOT;
  const rootArg = args.indexOf("--root");
  if (rootArg >= 0) {
    const value = args[rootArg + 1];
    if (value === undefined) {
      process.stderr.write("usage: agent_text_guard.ts [--root <dir>] [--self-test]\n");
      return 2;
    }
    root = path.resolve(value);
  } else if (args.length > 0) {
    process.stderr.write("usage: agent_text_guard.ts [--root <dir>] [--self-test]\n");
    return 2;
  }
  if (!fs.existsSync(root) || !fs.statSync(root).isDirectory()) {
    process.stderr.write(`agent-text-guard: root is not a directory: ${root}\n`);
    return 2;
  }
  const violations = scan(root);
  if (violations.length > 0) {
    for (const v of violations) process.stderr.write(`${v.file}:${v.line}: [${v.rule}] ${v.message}\n`);
    process.stderr.write(`agent-text-guard FAILED with ${violations.length} violation(s)\n`);
    return 1;
  }
  const agents = readText(root, path.join(root, "AGENTS.md")) ?? "";
  process.stdout.write(`agent-text-guard OK (AGENTS.md ${agents.replace(/\r\n/g, "\n").length} chars)\n`);
  return 0;
}

process.exitCode = main();
