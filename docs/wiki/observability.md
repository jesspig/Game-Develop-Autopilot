---
type: wiki
title: "项目级分段日志"
description: "项目内插件操作、CLI 操作、编辑器输出面板与调试器/游戏运行四类日志的目录布局、关联字段和读取方式"
tags: [observability, logs, project]
timestamp: 2026-12-19T15:30:00+08:00
resource: docs/wiki/observability.md
---

# 项目级分段日志

GDA 把日志写在目标工程自己的 `.gda/logs/` 下。插件侧操作、CLI 侧操作、编辑器输出面板与调试器/游戏运行各自独立分段，不写入用户目录，也不依赖编辑器面板仍在显示。游戏重启、面板清空或 CLI 超时后仍可直接读文件。

`.gda/logs/` 由项目 `.gitignore` 中的 GDA 托管块忽略；GDA 自己的日志不提交。日志内容由用户自行决定是否保存或分享，分享前检查其中是否含敏感信息。

## 日志目录

| 类别 | 目录 | 内容 |
| --- | --- | --- |
| 插件侧操作日志 | `operations/sessions/<plugin-session-id>/` | `meta.json` 与 `events.jsonl`；`operations/latest.json` 指向最近一段。记录插件收到的请求，以及校验、接受、开始、步骤、结果、失败、取消、超时和耗时；`request_id`、`task_id`、`trace` 用于关联。插件可见的连接错误以及插件系统/控制面诊断也写在这里。 |
| CLI 侧操作日志 | `cli/operations/runs/<cli-run-id>/` | `meta.json` 与 `events.jsonl`；`cli/latest.json` 指向最近一次运行。记录命令意图、目标解析、连接/鉴权、发送/等待、响应/失败/超时与退出码。 |
| 编辑器输出面板日志 | `editor-output/segments/<segment-id>/` | `meta.json` 与 `output.log`；`editor-output/latest.json` 指向当前段。保存输出面板可见的原始文本，也可能含面板显示的游戏转发文本。 |
| 调试器/游戏运行日志 | `debugger/runs/<run-id>/` | `meta.json` 与 `events.jsonl`；`debugger/latest.json` 指向最近一次运行。记录每次游戏运行的 stdout/stderr、`debugger.error`、`game.ready` 与生命周期事件；`debugger/sessions/<editor-session>.json` 记录编辑器调试会话与 game run 的关联。 |

以上路径均相对于 `<project>/.gda/logs/`。每段目录只在对应活动发生时创建；运行结束后保留旧段，不覆盖、不回写历史。四类日志的段目录按修改时间由旧到新轮转，默认保留至多 24 个且总字节至多 2GiB，当前活动段不参与删除；轮转只删旧段，不改写保留段的内容。

## 分段语义

- 插件侧操作按编辑器侧插件会话分段；同一次会话中的多次请求追加到同一 `events.jsonl`。
- CLI 侧操作按单次 CLI 运行分段。CLI 侧与插件侧各写各的日志，通过 `request_id` 核对；CLI 超时但插件最终完成是可解释的两边状态，不应把一侧的结束当作另一侧的事实。
- 编辑器输出按每次启动游戏划分新段，旧段封存保留。未运行游戏时也持续记录面板输出；GDA 日志面板的 Clear 按钮只清空当前显示（插件侧操作视图与综合视图同时清插件侧内存视图，文件源游标推进到当前末尾），不创建编辑器输出段，也不删除任何已写文件。
- 调试器/游戏运行日志只在游戏运行时产生，每次 game run 一段；运行结束后仍保留，不随面板清空移动。
- `meta.json` 记录该段标识、开始时间与状态；`events.jsonl` 每行一个结构化 JSON 事件；`output.log` 保留面板原始文本；`latest.json` 是便捷指针，不替代按段读取。

## 字段与关联

结构化 JSONL 事件公共字段包括 `schema_version`、`seq`、`ts_ms`、`ts`、`severity`、`type`、`message` 与 `data`，并以 `kind` 区分日志类型；插件侧带 `session_id`、`source`、`category`，CLI 侧带 `run_id`、`side`，调试器运行带 `run_id`、`pid`。操作事件可能带 `request_id`、`task_id`、`trace_id`、`span_id`、`cli_run_id`、`cli_project` 和 `duration_ms`；调试器事件带 `game.ready` 生命周期数据，`debugger.error` 的文件、行号、函数、错误码与说明在 `data` 中。

| 字段 | 说明 |
| --- | --- |
| severity | debug、info、warning、error |
| category | 仅插件侧操作日志使用，值为 operation、transport、system、resource |
| session_id / run_id / segment_id | 插件会话、CLI 运行或日志段的标识；按目录名也可定位同一段，编辑器输出与调试器运行不写事件 category |
| request_id | 跨 CLI 侧与插件侧核对同一次请求的关联键 |
| task_id / trace | 组合任务与追踪上下文的关联信息 |
| cli_run_id / cli_project | 插件侧记录请求来自哪次 CLI 运行及其所属项目，用于找到对应 CLI 侧日志 |
| data | 事件专属结构化对象，字段随 `type` 而定 |
| flags | 仅 CLI 侧 `cli.command` 记录本次命令出现的选项名（不含值），供覆盖统计推导定位、成员与确认维度 |

脱敏标记按写入侧区分：插件侧结构化 `data` 的敏感键值由 `sanitize_policy` 写成 `<REDACTED>`；CLI 侧结构化 `data` 中的敏感值由 CLI 日志写成 `[redacted]`。CLI 对 `--value` 按属性名、对 `--args` 按 JSON 键递归脱敏（嵌套对象与数组均覆盖），无法安全判断或解析失败时整体写 `[redacted]`；`flags` 只记选项名，不含值。原始面板文本按显示内容保存，不含结构化脱敏保证。读出层统一在 `gda log tail` 中脱敏：结构化敏感键、结构化字符串与原始文本内的敏感键值及写入侧 `<REDACTED>` 标记都输出为 `[redacted]`，落盘原文不改写（`data.unredacted` 为 true，`data.redacted` 表示本次读出是否脱敏）；`GDA_DESENSITIZE=0` 关闭读出脱敏。

## CLI 增量读取

`gda log tail [--source editor|debugger|plugin|cli|all] [--cursor CURSOR] [--limit N] [--since TS] [--type NAME] [--severity NAME] [--request-id ID] [--session-id ID] [--run-id ID]` 在 CLI 侧直接读取工程 `.gda/logs/` 下已落盘的分段并按读时元信息索引归并，不连接编辑器，编辑器或游戏重启后仍可读取。配合全局 `gda --wait SECONDS log tail ...` 可轮询本地新增完整行（0 到 60 秒，默认不等待）。`--source` 默认为 `all`；`--limit` 对每个选中源分别计数，范围 1 到 1000，默认 200；`--since` 接受 RFC3339 时间或 UTC 毫秒时间戳；纯文本行以所在段 `started_at_ms` 作为时间下界依据。

`data.lines` 按 `ts_ms` 升序归并，同时间戳按源顺序、段名与字节偏移稳定排序；每行统一带 `source`、`segment`、`segment_id`、`offset`、`line`、`started_at_ms`、`complete`、`ts_ms` 与 `redacted`，结构化行另附 `seq`、`type`、`severity`、`request_id`、`ts`、`session_id`、`run_id`、`game_run_id`、`cli_run_id`、`task_id` 等字段。`data.cursors` 为每个源给出 `v1` 游标（记录段与字节偏移），下次调用将 `--cursor` 传回即可只读增量内容；未指定游标时从每个源的最新段开始，过滤条件在推进游标前生效，被过滤掉的行不会重复出现。`data.truncated` 表示任一源达到本次行数或字节上限。`data.segments` 给出段级元信息索引，`data.links` 汇总 `debugger/sessions/*.json` 中的 `debugger_session_id` 与 `game_run_id` 关联及按时间窗口匹配的 `editor_segment_id`，`data.rotation` 给出轮转上限。命令仅消费已以换行符结束的完整行；游标指向的段已被轮转删除时返回明确错误（`cursor segment expired`，退出码 3），不静默跳到最新段。

`gda log status [--source editor|debugger|plugin|cli|all]` 本地只读报告各源段数、总字节、最新段元信息、轮转上限（`max_files` 为 24，`max_bytes` 为 2147483648）、读出脱敏状态与关联链。

## IPC 实时订阅推送

`gda log stream [--source editor|debugger|plugin|cli|all] [--severity error|warning|all] [--redact true|false] [--duration SECONDS] [--max-events N]` 在环回 IPC 上订阅控制面的日志推送流，把新输出与错误主动送到 Agent，不需要持续轮询磁盘。命令需要插件控制面在线，沿用目标定位、32 字节令牌鉴权、8 连接/16 在途与 4MiB 帧上限，只读且无需 `--confirm`。

订阅通过 `log.subscribe` / `log.unsubscribe` 方法管理，每个连接至多一个日志订阅，控制面最多同时保留 8 个日志订阅；连接关闭时自动清理。首次订阅把四类源的游标落在当前段末尾，不回放历史，只推送订阅完成后的新增完整行；历史与跨重启内容仍用 `gda log tail` / `gda log status` 读取。

插件在帧循环中节流扫描四类段（默认 200ms 一次，每轮至多 32 条，单条行上限 4096 字节，超长行截断并在 `dropped` 计数），以 GCP `kind` 为 `event`、`event_type` 为 `log.line` 的事件帧定向推送给订阅连接；`params` 中 `result` 为结构化行对象，含 `source`、`segment`、`offset`、`seq`、`severity`、`type`、`ts`、`message`、`request_id`、`line`、`redacted` 与 `dropped`。发送缓冲达到上限时记录丢弃告警，不静默溢出。

推送内容在服务端按读出层规则统一脱敏：结构化敏感键、文本内敏感键值及写入侧 `<REDACTED>` 标记均输出为 `[redacted]`，落盘原文不改写；`GDA_DESENSITIZE=0` 或 `--redact false` 关闭脱敏，`data.redacted` 表示本次推送是否脱敏。`--duration` 范围 1 到 60 秒（默认 10），`--max-events` 范围 0 到 1000（默认 0 表示仅按时长结束），返回 `data.events`、`data.truncated` 与 `data.duration_ms`。
## 直接查询

从工程根目录读取最近一段：

```bash
cat .gda/logs/operations/latest.json
cat .gda/logs/cli/latest.json
cat .gda/logs/editor-output/latest.json
cat .gda/logs/debugger/latest.json
```

按段查看事件与原始输出：

```bash
tail -n 50 .gda/logs/operations/sessions/<plugin-session-id>/events.jsonl
tail -n 50 .gda/logs/cli/operations/runs/<cli-run-id>/events.jsonl
tail -n 80 .gda/logs/editor-output/segments/<segment-id>/output.log
tail -n 80 .gda/logs/debugger/runs/<run-id>/events.jsonl
cat .gda/logs/debugger/sessions/<editor-session>.json
```

按请求或错误类型筛选：

```bash
rg '"request_id":"<id>"' .gda/logs/operations/sessions .gda/logs/cli/operations/runs
rg '"type":"debugger.error"' .gda/logs/debugger/runs
rg '"type":"operation.step"' .gda/logs/operations/sessions
```

CLI 超时后先分别查看 CLI 运行段与插件会话段，再判断请求是否完成；不要把面板清空理解成删除历史日志。面板按钮与过滤语义见[编辑器界面与支撑行为](modules/support.md)，分类约定见[工程约定](conventions.md)。
