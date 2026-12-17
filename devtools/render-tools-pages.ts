import fs from "node:fs";
import path from "node:path";
import { writeToolData } from "./commands/tool-audit";
import { PROJECT_ROOT } from "./lib/config";
import { renderToolPageBody } from "../tests/guard/tool_pages_render";

const baseline = writeToolData();
for (const group of ["A", "B"] as const) {
  const relative = `docs/wiki/modules/tools_ops_${group.toLowerCase()}.md`;
  const header = [
    "---",
    "type: wiki",
    `title: 域工具数据表（${group} 组）`,
    "description: 由工具注册定义生成的域工具与副作用清单。",
    "tags: [wiki, tools-ops]",
    `resource: ${relative}`,
    "---", "", "",
  ].join("\n");
  const file = path.join(PROJECT_ROOT, relative);
  fs.mkdirSync(path.dirname(file), { recursive: true });
  fs.writeFileSync(file, header + renderToolPageBody(baseline, group));
}
