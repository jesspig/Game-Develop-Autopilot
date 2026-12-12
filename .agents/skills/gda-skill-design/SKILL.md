---
name: gda-skill-design
description: "设计、拆分与校验 GDA 用户侧和维护侧技能册；涉及新增技能、改写 SKILL.md、frontmatter、描述触发、引用层级时使用。"
---

# 技能设计

技能是可被精确触发的指令册，不是脚本容器。先明确触发语、非目标、输入输出，再写正文。

## 结构规则

- 目录名等于 frontmatter `name`，入口固定 `SKILL.md`。
- frontmatter 仅 `name` 与 `description`；`description` 用双引号，写清“做什么 + 何时触发”。
- 用户侧只放 `SKILL.md` 与 `references/*.md`，不设 recipes 目录，不放脚本或一次性产物。
- 正文用祈使句；长资料下沉 references，一层引用，不二次跳转。
- 同一语言写作；不引用其他技能作为依赖。

## 内容边界

- 命令示例只用组合式：`gda [--backend name] <verb> --<dimension> value [flags]`、`driver list/describe/status/use`、`commands --format json`。
- 不写旧版本字面量、旧命令族、额外运行器、固定端口、工具数量或别名映射表。
- 必须体现 CLI 身份校验、唯一后端、headless-first、确认门与 `request_sent=false`、read-back、docs 发现、args-file、大输出、job/watch、失败分类。
- 用户入口册路由到其余专用册；专用册不互相假设存在。

## 校验

- 逐册检查行数预算与引用有效性。
- 扫描禁用字面量与旧命令；命令面与现场 `gda commands --format json` 对齐。
- 用真实任务试触发，留出负例；只记录结论，不把输出贴进仓库。

细则见 [authoring-checklist.md](references/authoring-checklist.md)。
