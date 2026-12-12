---
name: gda-project-authoring
description: "用 GDA 在 Godot 工程中创建或修改场景、节点、资源、脚本与项目设置并可靠保存；涉及项目搭建、资源装配、脚本生成、结构重构时使用。"
---

# 工程与内容构建

先校验 CLI 身份与后端，再用组合动词做事。本册负责“改什么”，命令语法由组合式命令册负责。

## 工作流

1. 确认目标工程与后端：`gda driver status`；必要时 `gda driver use --backend godot`。
2. 读现状：`gda tree --scene <path>`、`gda get --scene <path> --property <name>` 或 `gda list --resource <path>`。
3. 查能力：`gda list --docs`，用 `gda list --class <class> --what methods` 反射成员。
4. 改：用 `set/resource/file/call/txn` 组合；多步关联改动用 `txn`，不要拆成无核对的连续写。
5. 保存：写资源或场景后确认保存入口与路径，再用只读入口读回。
6. 报告：写明目标、改动、read-back 结果与未决风险。

## 约束

- `--backend` 唯一选择 `godot`；不接受隐式目标切换。
- 复杂脚本或属性参数用 `--args-file`；调用前确认文件在工程允许范围内。
- `--confirm` 只用于审阅过的高风险写；`confirmation_required` 不代表失败已执行。
- 覆盖、重命名、移动、删除按安全操作册处理。
- 不臆造类名、方法名、资源类型；先发现再写。
- headless-first：构建与保存不需要 GUI；只有需要视觉检查时才引入运行时验证册。

## 退出条件

- 目标路径存在且内容正确；关联引用仍可解析；
- 写操作逐项 read-back 成功；
- 大输出经裁剪后只保留证据字段；
- 临时参数文件已清理。

脚本与资源细节见 [authoring-patterns.md](references/authoring-patterns.md)。
