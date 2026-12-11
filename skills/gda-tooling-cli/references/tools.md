# Tools and capability primitives

## 发现

```bash
gda list --class Node2D --what methods,properties,signals
gda list --what docs
gda list --monitor --what builtin
gda list --scene Level/Player --what properties
```

能力来自 Godot 反射，不来自固定工具目录。`api_call` 与 `api_list` 是插件侧薄桥，CLI 的组合动词通过它们调用任意对象的 `callv`、`get_property_list`、`get_method_list` 与 `get_signal_list`。

## 通用调用

```bash
gda call --singleton Engine --method get_version_info
gda call --singleton Performance --method get_monitor --args '[0]'
gda get --scene Level/Player --property position
gda set --scene Level/Player --property visible --value false --confirm
```

## 能力来源分层

1. Godot API 直接可达的能力：由组合命令经反射调用。
2. Godot 提供机制但无查询接口的日志/错误历史：由薄 Logger 适配。
3. GDA 自有业务（日志、轨迹、IPC、注册表、文档缓存）：仅这些保留自研。

## 验证

读回验证结果；`ok=true` 只表示调用成功，不表示意图已达成。
