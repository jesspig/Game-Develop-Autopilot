---
type: 模块文档
title: 组合式技能册与 references
description: 用户侧 7 册技能书（入口卡 + 6 册领域技能，共 25 个 .md）、按要点分册的 references、静态模板 assets、组合式 CLI 契约、加载预算、构建管线与守卫规则
tags:
  - 模块
  - 技能
  - references
  - CLI
  - composed
  - 守卫
timestamp: "2026-12-13T22:40:00+08:00"
resource:
  - skills/
  - tools/embed_skills.ts
  - tests/guard/skills_guard.ts
---

# 组合式技能册与 references（`skills/`）

> 当前状态：用户侧共 7 册组合式技能，共 25 个 `.md`（7 份 `SKILL.md` + 17 篇按要点组织的 references + 1 个 asset 模板）；入口卡无独立 reference，其余技能按信息包分册；没有 recipes 目录。维护侧 `.agents/skills/` 另有 5 册内部维护技能，共 19 个 `.md`（5 份 `SKILL.md` + 10 篇 references + 4 个 assets 模板），两套目录不互相引用、不互相包含、不相互同步。

## 目录结构

用户侧 `skills/` 7 册：

| 技能册 | 角色 | references |
| --- | --- | --- |
| `gda-bootstrap` | 总入口：校验身份、读取命令契约、固定后端、路由到领域册 | 无；详细内容由被路由的领域册承担 |
| `gda-command-composition` | 组合式命令语法、发现、输出裁剪、计时器、失败分类 | `construction-and-args.md` / `discovery-and-reflection.md` / `failure-and-long-tasks.md` |
| `gda-project-authoring` | 建工程、场景、资源、脚本、装配与保存 | `read-before-write.md` / `change-patterns.md` / `transaction-and-save.md` |
| `gda-runtime-verification` | 运行、调试、输入、视觉取证与导出 | `headless-runtime.md` / `visual-evidence.md` / `runtime-failures.md` |
| `gda-safe-operations` | 确认门、幂等、读回、回滚与失败恢复 | `risk-and-confirmation.md` / `unknown-result-recovery.md` / `rollback-and-sensitive-data.md` |
| `gda-game-jam-delivery` | 限时交付、最小闭环与验收收尾 | `scope-and-timebox.md`；`skills/gda-game-jam-delivery/assets/delivery-report.template.md` |
| `gda-blender-modeling` | Blender 一次性脚本建模回路与 glTF 导出对接 | `loop-and-launch.md` / `background-patterns.md` / `modeling-api-map.md` / `render-verify-export.md` |

- 每册 = `<name>/SKILL.md` + 0 到多篇 `references/*.md` + 可选 `assets/*.md`；references 放说明、判据、失败分支与恢复流程，assets 放可直接复制填写的静态模板；`SKILL.md` 逐项写清加载条件。用户侧共 25 个 `.md`（7 份 `SKILL.md` + 17 篇 references + 1 个 asset），无 `recipes/` 目录，不设 `scripts/`。`gda-blender-modeling` 是 skills-only 后端：不经 gda 命令面，Agent 生成一次性脚本以 Blender 后台模式执行，脚本只放临时目录、不入库。
- `SKILL.md` frontmatter 只允许 `name` 与 `description`；`references/` 不带 frontmatter，首行为 `#` 标题。
- 入口卡 `gda-bootstrap` 承担 CLI-only 身份校验、动态发现、确认门、读回、headless-first 与一级路由；入口卡本身无 reference，领域细节由各领域册及其按要点组织的 references 承担。
- 维护侧 `.agents/skills/` 5 册：`gda-repo-change-gate` / `gda-skill-design` / `gda-doc-maintenance` / `gda-jam-maintenance` / `gda-composed-e2e`，各含 `SKILL.md` 与 `references/*.md`，只服务本仓库维护，不面向用户安装。

## 入口卡组合式 CLI 契约

入口卡 `gda-bootstrap/SKILL.md` 必须体现以下契约；详细调用构造与失败恢复由 [`gda-command-composition`](../../skills/gda-command-composition/SKILL.md) 的 references 承担：

### 身份与命令面

- `gda --version` 先看版本与构建信息；`gda commands --format json` 读命令契约，确认 `surface=composed` 与 `aliases=[]`。
- 组合面动词仅 `get/set/list/call/signal/tree/resource/file/exec/txn/watch`；驱动入口 `gda driver list` / `gda driver describe --backend godot` / `gda driver status` / `gda driver use --backend godot` 确认动作与当前目标。
- 命令形状：`gda [--backend godot] <verb> --<dimension> value [flags]`；动词、定位维度、成员名与工具名一律现场读取命令契约或反射发现，不写死。
- 身份或命令面不符合就停下报告，不用猜测命令或旧写法继续。

### 参数、输出与确认

- `--backend` 是唯一后端选择，一次调用只用一个；`--args-file` 承载复杂 JSON 参数对象，不把长参数拼进命令行。
- `--format json` 取结构化结果；大输出用字段过滤、`--tail`、`--cursor`、`--limit` 裁剪，不整段贴进上下文。
- 写操作先审阅目标、字段、值与影响范围，再加 `--confirm`；缺确认返回 `confirmation_required` 且 `request_sent=false`，表示请求未送达目标，不代表可以盲目重试。
- 失败按 usage / environment / confirmation / business / unknown 分类：读信封 `error.code`、`message`、`retryable`、`request_sent`；结果未知时用只读动词读回，`watch` 仅创建计时器，不重复提交。

### 默认姿态与读回

- headless-first：除视觉取证外不主动启动 GUI；视觉取证才打开可见窗口并留下截图或录像证据。
- 诊断与文档发现用 `gda list --docs`；反射能力用 `gda list --class <name> --what methods` 等只读入口。
- read-back 是交付条件：写、删、移动、运行、信号之后都要再用 `get/list/tree` 或相应只读入口核对。
- `watch` 只创建一次性计时器，没有 job-id 或终态入口；结果以只读动词读回为准，超时只重连，不重启第二份。

## 加载预算

按文件实际空白分词统计，不在技能正文固化数值；守卫常量在 `tests/guard/skills_guard.ts`。

| 项 | 上限 |
|---|---:|
| 单文件 | 2,000 tokens |
| 全量加载 | 24,000 tokens |

超预算先拆重复段落，再删低价值示例；不得删安全段。

## 构建管线

- 构建期 [`cmake/skill_gen.cmake`](../../../cmake/skill_gen.cmake) 调用 [`tools/embed_skills.ts`](../../../tools/embed_skills.ts)，把 `skills/` 嵌入 `build/generated/skill_content_embedded.h`；`SKILL_COUNT=7` 指技能书册数（入口卡 + 6 册领域技能），当前 `skills/` 下共 25 个 `.md`（7 份 `SKILL.md` + 17 篇 references + 1 个 asset），无 recipes、无 scripts。
- 嵌入头由生成器产出，禁止手工编辑；改内容后重新 configure 或重新构建以刷新嵌入头。

## 安装、升级同步与回滚

- 安装入口 `install skills` / `skill install` 与 `update skills` 共用受管同步：C++ CLI 的服务层计算旧清单与新清单 diff，逐文件临时写入 + 原子替换，失败按备份反向恢复并清理 `*.tmp`。
- 安装目录内的 `.gda-skills-manifest.json` 记录实际使用的版本与受管文件清单；安装报告输出真实版本与摘要，不回报缓存假版本。
- 删除范围仅限同一受管书内、以 `.md` 结尾且不在新清单中的旧 reference；跨技能书、清单外路径、`..` 逃逸与非文件路径一律拒绝。清单外的顶层目录（用户自建技能）只列入 `preserved`，永不删除。
- `retired` 目录只在 `--prune`（sync 的 `--force` 亦隐含）下清理，先原子改名到临时备份，全部写盘成功后删除备份；失败恢复原目录。
- 内容 digest 损坏、旧清单 schema 非法或越界声明时拒绝同步；`--force` 可重建受管文件与清单，但不会碰清单外目录。
- 受管同步在技能安装/升级时由服务层执行；`--force` 可重建受管文件与清单，但不会碰清单外目录。

## Guard 与测试

- [`tests/guard/skills_guard.ts`](../../../tests/guard/skills_guard.ts)：`--self-test` 验证负例样本逐条被拒；普通模式用 `gda commands --format json` 的契约块对 `skills/` 全量检查，并校验 7 册书名、references/assets 一跳可达与 0 个 recipes。
- [`tests/unit/skill_gen_test.cpp`](../../../tests/unit/skill_gen_test.cpp)：校验嵌入技能文件数为 25、组合式命令面与无旧协议词。
- 常用验证：`bun tests/guard/skills_guard.ts --self-test`、`bun tests/guard/skills_guard.ts --exe build/debug/gda-cpp`、`ctest --preset debug -R "Skill|skills_guard"`。

## 维护步骤（改结构时）

1. 修改 `skills/`，保持相对路径、frontmatter、组合式命令词表、JSON key 与动作一致。
2. 结构或文件数变化时，同步 `tools/embed_skills.ts` 的 `SKILL_COUNT`、`tests/unit/skill_gen_test.cpp` 的 `kSkillFileCount` 与 `tests/guard/skills_guard.ts` 的 `BOOKS`、预算常量；不引入 recipes 目录。
3. 改完内容后重新构建以刷新嵌入头。
4. 依次运行守卫 `--self-test`、守卫、生成器与 ctest 技能子集。

## 失败签名

| 症状 | 原因 | 首步动作 |
|---|---|---|
| `mcp` / `migrated-flag` | 正文仍含旧协议词或已迁移 flag | 改为组合式 CLI-only 写法 |
| `drift-count` / `drift-version` / `drift-alias-table` | 固化数量、版本窗口或迁移表 | 改为动态发现规则 |
| `entry-cli-only` / `entry-routing` | 入口卡缺身份校验/契约/确认/read-back/路由 | 补齐入口卡契约 |
| `book-count` / `skill-path` / `recipe-present` | 册数、路径不符或出现 recipes | 按 7 册 25 文档结构修正 |
| `json-key` / `json-action` / `json-parse` | JSON 示例不合 schema | 按 envelope/action schema 修正 |
| `budget-file` / `budget-total` | 加载预算超限 | 拆重复、删低价值示例，不动安全段 |
| `asset-drift` | 改了内容但没重建嵌入头 | 重新 configure / 构建 |
