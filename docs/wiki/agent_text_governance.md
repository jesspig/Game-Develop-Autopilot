---
type: 工程约定
title: 面向代理文本治理
description: AGENTS.md 与技能册的规则分类、代码化落点与实证结论：哪些文本值得占用上下文窗口
tags:
  - 约定
  - 技能
  - 守卫
timestamp: "2026-12-13T04:43:41+08:00"
resource: tests/guard/agent_text_guard.ts
---

# 面向代理文本治理

本文是面向代理的非结构化文本（`AGENTS.md`、`.agents/skills/`、`skills/`、本知识库规格页与 `conventions.md` 守卫表）的规则分类与执法落点。每条约束只允许一个权威落点：可判定的进守卫/测试/类型，判断类留最小正文并写明理由。预算常量以守卫文件为准，本文不复制会漂移的数值。

## 分类总表

| 文本面 | 规则类型 | 执法落点 | 正文去留 |
| --- | --- | --- | --- |
| `AGENTS.md` 常用命令 | 可执行文件参数 | `devtools/main.ts`、`CMakePresets.json` | 只留命令指针（数行），参数在可执行文件内自描述 |
| Godot API 主线程纪律、禁 `execute_sync` | 可判定 | `main_thread_guard`、`agent_text_guard` | 指针一行，不复述 |
| 新增 C++ 编译单元双登记 | 可判定 | `source_manifest_guard` | 指针一行 |
| C++ 禁注释 | 可判定 | `comment_guard` | 指针一行 |
| 工具命名 | 可判定 | `ToolNamingConventionTest` | 指针一行 |
| 版本单一来源与 `0.y.x` 形状 | 可判定 | `version_sync_guard` | 指针一行；`y` 递增与去 `-dev` 属判断项 |
| 安全默认（环回、脱敏默认、`confirm`、导出拒调） | 代码行为 | `server_context`、`sanitize_policy`、`dispatch` 强制 | 一行总述，不逐项复述 |
| 用户技能 `skills/` 内容与预算 | 可判定（仓内） | `skills_guard` | 正文保留：消费发生在用户机，仓内守卫不存在于该上下文 |
| `.agents/skills/` 维护册 | 可判定结构 + 判断方法 | `agent_text_guard` | 结构受守卫；评估/选矩阵等方法正文保留 |
| wiki 路径、数值、工具页 | 可判定 | `wiki_guard` | 规格正文保留作按需参考，数值只在基线 JSON 与数值核算总表 |
| 范围纪律、不可逆确认、分支与提交策略 | 判断 | 无自动门禁 | `AGENTS.md` 判断项小节（常驻、短） |

## 实证依据

- **执法独立性**：守卫自测以注入违规样本运行，结论不依赖任何正文是否在上下文：删除 `AGENTS.md` 的复述行后，违规仍在 ctest/CI 阶段被拦截（`agent_text_guard --self-test` 与实树变异各验一轮）。
- **常驻成本**：`AGENTS.md` 与十一册技能 `description` 合计为千余字符量级；描述常驻、技能正文按触发加载。常驻面只承载判断项与指针是性价比最高的分配。
- **仓外消费**：`skills/` 安装到用户机后不存在 ctest 门禁，其 read-back、失败分类、确认流只能靠正文；仓内代码化不能替代仓外上下文，这是用户技能正文值得保留的根本原因。
- **按需参考**：知识库规格页不进入默认上下文，作人类与代理按需查阅；价值在可检索与被守卫钉住的数值/路径一致性，不在常驻量。

## 新增守卫覆盖（此前无门禁的缺口）

`agent_text_guard` 覆盖：`AGENTS.md` 字符预算与执法指针、`.agents/skills` 的 frontmatter（`name` 与目录一致、仅 `name`/`description`、双引号描述）、册内布局、一层引用与断链、双技能树隔离、字面版本与 git ref 钉死、以及 `src/`/`tests/` 中复活 `execute_sync`。

## 维护规则

1. 新增约束先问能否判定：能则进守卫/测试并补自测样本，正文只留指针。
2. 判断项必须写明「为何不能自动判定」再进 `AGENTS.md` 或技能正文。
3. 预算改动改守卫常量并同步本页落点，不在多处复制数值。
