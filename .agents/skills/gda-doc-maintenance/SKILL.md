---
name: gda-doc-maintenance
description: "维护 GDA 仓库文档口径；wiki、README、变更记录、命令示例、数值或交叉链接不一致时使用；“文档过期”“口径不一致”时使用。"
---

# 文档维护

文档只记录稳定事实；运行时数量以当轮统计为准，历史表述要带时间点与上下文。

## 维护流程

1. 判定文档类别：用户说明、wiki 事实页、变更记录、维护索引；列出旧口径与新口径对照，不把历史记录改写成本轮状态。
2. 命令示例按 `gda --help` → `gda discover --instances` → `gda discover --format json`（或 `gda commands --format json`）→ `gda <action> --help` 逐层核对，按当前目录的 `cli_version`、`action × dimension × input_schema` 与 `confirmation` 校验单步或 `program.run` 组合程序示例，逐步检查确认门与写后读回。
3. 检查交叉链接、标题、术语；数值以运行时统计或明确来源为准。
4. 只改授权文档，发现源码或技能问题只报告；校验链接与术语后记录结论，不把命令输出贴进文档。

## 口径规则

- 不写固定工具数、固定端口、别名映射表、额外运行器或旧版本字面量；不记录 git 工作树/远端状态，不把未提交、未推送、待合并写进持久文档。
- 高风险确认、headless-first、read-back、失败分类保持一致表述；变更记录写“改了什么、为什么、如何验证”，不贴日志全文。

## 边界

本册不改守卫与构建文件；涉及技能内容改动转技能设计册的范围判定，但不在无授权时执行。

细则见 [doc-type-and-canonical.md](references/doc-type-and-canonical.md) 与 [link-number-history-audit.md](references/link-number-history-audit.md)。