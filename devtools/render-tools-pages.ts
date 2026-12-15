#!/usr/bin/env bun
// 生成关系：本脚本从 tests/data/tool_catalog_baseline.json 读取工具目录基线，
// 调用 tests/guard/tool_pages_render.ts 的 renderToolPageBody 确定性渲染正文，
// 保留 docs/wiki/modules/tools_ops_a.md 与 tools_ops_b.md 现有 frontmatter（至第二个 --- 行），
// 将 frontmatter 之后的正文替换为渲染结果写回。wiki_guard 对两页做同一渲染的重生成比对，勿手改页面正文。
// 运行方式：在仓库根执行 bun devtools/render-tools-pages.ts（无参）。

import fs from "node:fs";
import path from "node:path";
import { fileURLToPath } from "node:url";

import { renderToolPageBody, type ToolPageBaseline, type ToolPageGroup } from "../tests/guard/tool_pages_render";

const ROOT = path.resolve(fileURLToPath(new URL("..", import.meta.url)));

function splitFrontmatter(text: string): string[] {
  const lines = text.replace(/\r\n/g, "\n").replace(/\r/g, "\n").split("\n");
  if (lines[0]?.trim() !== "---") return [];
  for (let index = 1; index < lines.length; index += 1) {
    if (lines[index].trim() === "---") return lines.slice(0, index + 1);
  }
  return [];
}

function main(): number {
  const baselineFile = path.join(ROOT, "tests", "data", "tool_catalog_baseline.json");
  const baseline = JSON.parse(fs.readFileSync(baselineFile, "utf8")) as ToolPageBaseline;
  const pages: Array<{ group: ToolPageGroup; relative: string }> = [
    { group: "A", relative: "docs/wiki/modules/tools_ops_a.md" },
    { group: "B", relative: "docs/wiki/modules/tools_ops_b.md" },
  ];
  for (const page of pages) {
    const file = path.join(ROOT, page.relative);
    const existing = fs.existsSync(file) ? fs.readFileSync(file, "utf8") : "";
    const frontmatter = splitFrontmatter(existing);
    const body = renderToolPageBody(baseline, page.group);
    const content = frontmatter.length > 0 ? frontmatter.join("\n") + "\n\n" + body : body;
    fs.mkdirSync(path.dirname(file), { recursive: true });
    fs.writeFileSync(file, content, "utf8");
    process.stdout.write(`rendered ${page.relative}\n`);
  }
  return 0;
}

process.exit(main());
