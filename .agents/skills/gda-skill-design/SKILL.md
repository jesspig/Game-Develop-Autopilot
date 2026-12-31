---
name: gda-skill-design
description: "设计或改写 GDA 技能册；新增 skill、改 SKILL.md/frontmatter/描述触发/引用层级或“skill 触发不准”时使用；只管技能内容。"
---

# 技能设计

技能是可被精确触发的指令册。先明确触发语、非目标、输入输出，再写正文。

## 结构规则

- 结构由守卫强制，不在此复述：仓库册见 `agent_text_guard`，用户册见 `skills_guard`（目录名与入口、frontmatter 字段与引号、文件布局、行数预算与引用完整性均以各守卫为准）。
- 正文用祈使句；长资料下沉 references，一层引用，不二次跳转；同一语言写作，不引用其他技能作为依赖。

## 内容边界

- 命令示例只用三段式与通用调用形态，用 `gda --help`、`gda discover --instances`、`gda discover --format json` 和 `gda <action> --help` 逐层查证，以 `input_schema` 与 `confirmation` 为准；不写旧版本字面量、旧命令族、额外运行器、固定端口、工具数量或别名映射表。
- 必须体现 CLI 身份校验、环回实例与 `--backend`/`--instance` 固定、headless-first、确认门与 `request_sent=false`、写后读回、渐进帮助与反射发现、`--args` 与允许的临时参数文件、延迟返回的按目录续查、组合程序预检与逐步确认、失败保留现场、六态退出码与目录错误码；用户入口册路由到其余专用册，专用册不互相假设存在。

## 校验

- 行数预算与引用有效性以 `agent_text_guard`、`skills_guard` 为准；扫描禁用字面量与旧命令，命令面与现场 `gda discover --format json` 对齐。
- 用真实任务试触发，留出负例；只记录结论，不把输出贴进仓库。

细则见 [description-and-triggers.md](references/description-and-triggers.md)、[reference-layering.md](references/reference-layering.md) 与 [skill-evaluation.md](references/skill-evaluation.md)。