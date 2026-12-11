# CLI 载体（`src/cli/`，命令 `gda`）

> 本节描述 0.4.0 起的组合式命令面。CLI 是零依赖 C++17 单可执行文件，通过 `--backend` 选择目标软件；当前仅 `godot` 后端。

## 命令形式

```bash
gda [--backend <backend>] <verb> --<ref-dimension> <value> [flags]
gda get --scene Level/Player --property position
gda set --scene Level/Player --property visible --value false --confirm
gda call --singleton Engine --method get_version_info
gda list --class Node2D --what methods
gda driver list
```

动词集合：`get`、`set`、`list`、`call`、`signal`、`tree`、`resource`、`file`、`exec`、`txn`、`watch`。定位维度：`--scene`、`--resource`、`--object-id`、`--memory`、`--class`、`--singleton`、`--monitor`、`--group`、`--logs`、`--debugger`、`--docs`、`--process`。

## 分层

| 层 | 目录 | 职责 |
| --- | --- | --- |
| 入口 | `src/cli/main.cpp` | 全局 flag、driver、组合解析与执行 |
| 规格 | `src/cli/spec/` | `InvocationPlan`、组合词法、全局选项 |
| 后端 | `src/cli/backends/` | 后端注册、能力协商、Variant 桥 |
| 服务 | `src/cli/services/` | IPC、目标寻址、缓存、文档、更新 |
| 平台 | `src/cli/platform/` | Win32/POSIX 隔离 |

## 能力与分层

引擎自身能力经 Godot API 反射获取，CLI 只把 flag 变为 `callv`/`set_indexed` 参数。日志与错误历史使用薄 Logger 适配；GDA 自有日志、轨迹、IPC 与注册表保留自研。

## 信封与退出码

统一信封字段：`schema_version`、`ok`、`command`、`data`、`error`、`meta`、`warnings`。退出码：0/1/2/3/4/130。

## 验证

`ctest --preset debug` 全量；`tests/cli/golden` 按新面重采；守卫覆盖 skills、源清单、跨语言契约与可靠性。
