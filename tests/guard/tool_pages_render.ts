// 域工具数据表正文的确定性渲染：从 tests/data/tool_catalog_baseline.json 生成
// docs/wiki/modules/tools_ops_a.md 与 tools_ops_b.md 的 frontmatter 之后正文。
// wiki_guard 以本模块重生成正文与页面正文逐行比对，devtools/render-tools-pages.ts 以本模块写回页面。

export type ToolPageTool = {
  name: string;
  domain: string;
  side_effect: string;
};

export type ToolPageBaseline = {
  by_domain: Record<string, number>;
  tools: ToolPageTool[];
  alias_mappings?: Array<{ name: string; canonical: string }>;
  domain_total?: number;
};

export type ToolPageGroup = "A" | "B";

function isGroupAdomain(domain: string): boolean {
  const first = (domain.charAt(0) || "").toUpperCase();
  return first >= "A" && first <= "M";
}

export function renderToolPageBody(baseline: ToolPageBaseline, group: ToolPageGroup): string {
  const byDomain: Record<string, number> = baseline.by_domain ?? {};
  const tools: ToolPageTool[] = Array.isArray(baseline.tools) ? baseline.tools : [];
  const aliasMappings = Array.isArray(baseline.alias_mappings) ? baseline.alias_mappings : [];
  const allDomains = Object.keys(byDomain).sort();
  const groupDomains = allDomains.filter((domain) => (group === "A" ? isGroupAdomain(domain) : !isGroupAdomain(domain)));
  const otherGroup: ToolPageGroup = group === "A" ? "B" : "A";
  const otherCount = allDomains.length - groupDomains.length;
  const toolsByDomain = new Map<string, ToolPageTool[]>();
  for (const tool of tools) {
    if (typeof tool?.name !== "string" || typeof tool?.domain !== "string") continue;
    const list = toolsByDomain.get(tool.domain) ?? [];
    list.push(tool);
    toolsByDomain.set(tool.domain, list);
  }
  const countOf = (domain: string): number => {
    const declared = byDomain[domain];
    return typeof declared === "number" && Number.isFinite(declared) ? declared : (toolsByDomain.get(domain) ?? []).length;
  };
  const groupToolTotal = groupDomains.reduce((sum, domain) => sum + countOf(domain), 0);
  const aliasesByCanonical = new Map<string, string[]>();
  for (const mapping of aliasMappings) {
    if (typeof mapping?.name !== "string" || typeof mapping?.canonical !== "string") continue;
    const list = aliasesByCanonical.get(mapping.canonical) ?? [];
    list.push(mapping.name);
    aliasesByCanonical.set(mapping.canonical, list);
  }
  const domainList = groupDomains.length > 0 ? groupDomains.join("、") : "无";
  const lines: string[] = [
    `# 域工具数据表（${group} 组）：${groupDomains.length} 域 ${groupToolTotal} 工具`,
    "",
    `分组约定：本页与 ${otherGroup} 组页按基线域名字母序分组，A 组为首字母 A 起至 M 起的域，B 组为 N 起至尾的域。字母组界是本文档的分组约定，不按工具数划分；守卫只校验两组并集覆盖固定域集，不校验组界。`,
    "",
    `${group} 组含 ${groupDomains.length} 个域：${domainList}。固定域集为基线 \`by_domain\` 的 ${allDomains.length} 个键，本组 ${groupDomains.length} 域与 ${otherGroup} 组 ${otherCount} 域的并集恰为该域集，无重复无遗漏；同一工具不跨组重复出现。元工具与系统工具不在本组，其构成见注册页。计数方法为基线 \`tools\` 数组中按 \`domain\` 归属统计，本轮总计 ${groupToolTotal} 个。`,
    "",
    "各域小节的表格中，工具列逐行列出工具名，副作用列写基线 `side_effect` 取值原文；别名列只列基线别名映射中存在且规范指向为该行工具的别名，无别名时留空。别名条目不重复计入工具总数。本页由 `bun devtools/render-tools-pages.ts` 从 `tests/data/tool_catalog_baseline.json` 生成，勿手改。",
  ];
  for (const domain of groupDomains) {
    lines.push("");
    lines.push(`## ${domain}（${countOf(domain)}）`);
    lines.push("");
    lines.push("| 工具 | 副作用 | 别名 |");
    lines.push("| --- | --- | --- |");
    for (const tool of toolsByDomain.get(domain) ?? []) {
      const sideEffect = typeof tool.side_effect === "string" ? tool.side_effect : "";
      const aliases = aliasesByCanonical.get(tool.name) ?? [];
      const aliasCell = aliases.map((alias) => "`" + alias + "`").join(" ");
      lines.push(`| \`${tool.name}\` | ${sideEffect} | ${aliasCell} |`);
    }
  }
  return lines.join("\n") + "\n";
}
