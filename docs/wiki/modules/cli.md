---
type: wiki
title: "命令行载体契约"
description: "按三段式选择环回实例、发现当前动作目录、按目录三层绑定并经 program.run 执行，逐步确认并回读结果"
tags: [cli, contract]
timestamp: 2026-12-17T23:40:00+08:00
resource: docs/wiki/modules/cli.md
---

# 命令行载体契约

## 三段式入口

协议不定义业务动作名与对象模型。命令按三段式工作：

1. 选后端与实例：`gda --help` 只展示阶段入口，不硬编码动作名。`gda discover --instances` 查看项目 `.gda/instances` 中的环回登记（仅允许 `127.0.0.1` 与 `::1`），`gda discover --prune-stale` 显式清理失效登记。用 `--backend` 与 `--instance` 唯一选定目标。
2. 发现目录：`gda discover --help` 查看渐进帮助；`gda discover --format json`（或 `gda commands --format json`）输出当前实例目录根对象并附 `cli_version`。目录由后端经 `capabilities.get` 自报 `action × dimension × input_schema`，每轮重新发现，不缓存上轮目录。
3. 校验并执行：`gda discover --action <name>` 或 `gda <action> --help` 显示 `description`、`dimensions`、`input_schema` 与 `confirmation`。按目录三层绑定动作、维度与目标，校验参数与确认门后经 `program.run` 执行。

## 通用调用形态

`gda <action> --backend NAME --instance ID --<dimension> TARGET --args JSON --confirm`

`<action>` 与 `<dimension>` 均从本轮目录读取，不硬编码具体动作名或引擎专属目标路径语法。`--args` 的 JSON 形状须匹配 `input_schema`；目录标为需确认的动作审阅目标、参数与影响面后才给 `--confirm`。写入后另发只读探测读回同一目标，核对 `ok`、`data` 与 `error`。需要保留原状态时，按相同步骤恢复原值。确认边界见[安全契约](../security_contract.md)。

## 组合程序与引用

组合程序中的绑定名只在本轮有效，必须唯一且先定义后引用。在 `--args` 中使用单键 `$ref` 或 memory handle 引用前序结果，保留类型约束。执行前插件预检整份计划，预检失败不执行任何步骤；执行中某步失败时保留已执行步骤与失败步，后续停止，先前写入可能已生效，重试前先读回现场。详见[计划执行与失败处理](../tool_base_design.md)。

## 目录错误、结果与等待

未知 action 返回错误码 `21`，未知 dimension 返回 `22`，目录外参数返回 `23`，目录或实例代次失配返回 `24`；遇到这些错误重新走三段式发现，不复用旧目录。默认等待到请求超时；若收到延迟返回标识，在同一实例按目录的取回规则续查，避免重复写入。

单步直接读取 `data.value`，多步按顺序读取 `data.results` 中的 `ok` 与 `value`。执行中失败时，`error.message` 给出失败原因，`error.results` 包含已执行步骤及失败步；预检失败没有已执行步骤。

## 字段投影、输出流与程序化输入

需要只保留结果对象的部分键时，按目录允许的字段投影选项裁剪，值为逗号分隔的键名；信封顶层键保持不变。复杂参数通过 `--args` 或允许的临时参数文件传入，避免 shell 引号转义；参数文件与标准输入的配合按目录说明使用。stdout 只输出统一 JSON 信封，诊断与建议写入 stderr；管道中默认输出紧凑单行，`--pretty` 仅用于终端阅读。

## 只检模式与脚本分支

在命令外层加 `--dry-run` 时，CLI 先向已选实例只读查询 `capabilities.get` 获取本轮目录，仅在本地校验语法、目录绑定、参数形状与确认门，不发送 `program.run`、不改动目标工程、不写 CLI 操作日志。未确认的需确认步骤仍返回退出码 4 且 `request_sent=false`，只检不能绕过确认；它也不校验目标在编辑器中是否真实存在，需要该结论时另行只读探测。

脚本按六态退出码分支：`0` 成功、`1` 操作失败、`2` 传输失败、`3` 用法错误、`4` 需确认、`130` 中断；错误码 `0`/`1`/`6..24`。新增字段或错误码属于兼容变更；删除字段、改变退出码语义或改变信封顶层键属于破坏性变更，须按版本策略随主版本发布，不静默修改。

## 进程契约

`--version` 输出与根 `VERSION` 一致。命令失败应检查退出码和统一信封中的 `error`。stdout 只写 JSON 信封，诊断与建议写入 stderr。测试入口见[测试体系](../tests.md)，构建入口见[构建与部署](../build.md)。

## 组合程序示例

目录驱动的组合程序逐项声明 `action`、`dimension`、`target` 与 `args`，用单键 `$ref` 引用前一步结果；确认门按目录声明执行：

```json
{
  "v": 1,
  "backend": "<backend>",
  "steps": [
    {"action": "<read_action>", "dimension": "<dimension>", "target": "<target>", "as": "before"},
    {"action": "<write_action>", "dimension": "<dimension>", "target": "<target>",
     "args": {"value": {"$ref": "before"}}, "confirm": true}
  ]
}
```
