# CLI

## 前置检查

```bash
gda driver list
gda driver status
gda driver describe --backend godot
```

`--backend` 选择目标软件；当前仅注册 `godot`。优先级依次为 `--backend`、`GDA_BACKEND`、`config.json` 的 `default_backend`、内置默认值。

## 组合命令形式

```bash
gda --backend godot get --scene Level/Player --property position

gda get --scene Level/Player --property position
gda set --scene Level/Player --property visible --value false --confirm
gda call --scene Level --method find_children --args '["Enemy*","Node2D"]'
gda list --class Node2D --what methods,properties
gda list --monitor --what builtin
```

动词固定为 `get`、`set`、`list`、`call`、`signal`、`tree`、`resource`、`file`、`exec`、`txn`、`watch`。对象由定位维度指定：`--scene`、`--resource`、`--object-id`、`--memory`、`--class`、`--singleton`、`--monitor`、`--group`、`--logs`、`--debugger`、`--docs`、`--process`。

## 参数

- `--property <name>`：属性名。
- `--method <name>`：方法名。
- `--signal <name>`：信号名。
- `--what <members>`：`properties`、`methods`、`signals`、`docs`。
- `--value <json>`：Variant 值，支持 Godot 38 种类型提示。
- `--args <json-array>`：方法参数数组。
- `--confirm`：高风险操作确认。

## 后端管理

```bash
gda driver list
gda driver describe --backend godot
gda driver use --backend godot
gda driver status
```

## Envelope

每条命令输出统一信封：`schema_version`、`ok`、`command`、`data`、`error`、`meta`、`warnings`。退出码：0 成功、1 工具失败、2 传输失败、3 用法错误、4 需要确认、130 中断。

## 失败分支

- 用法错误（3）：检查动词、定位维度与 flag。
- 未知后端：执行 `gda driver list`。
- 后端不支持某维度：`gda driver describe --backend <name>`。
- 需要确认（4）：复核摘要后加 `--confirm`。
