# Offline behavior

无实例时 `get`/`set`/`call` 等组合命令返回退出码 2，错误信息说明没有可用实例。`driver` 子命令与 `--help`、`--version` 不需要实例。

```bash
gda driver list
gda driver status
gda --version
```

工具发现需要活体实例；无法连接时按错误提示启动 Godot 编辑器并检查插件。
