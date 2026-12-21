# 同步两个角色的可见性

先确认编辑中场景根下已有 `Actor` 和 `Peer`，两者都有布尔属性 `visible`。把 `Peer` 的原值记作恢复依据。

## 先读基线

查 `gda --batch --help`。将以下内容送入 `gda --batch --wait 5` 的标准输入，每行是一个 JSON 字符串数组，省略程序名。工程、实例、后端和等待选项放在外层。

```jsonl
["get","--scene","Actor","--as","actor"]
["get","--memory","actor","--property","visible"]
["get","--scene","Peer","--property","visible"]
```

按顺序核对 `data.results` 中各步的 `ok` 和 `value`。首步返回带 `object_id` 的对象，第二步用 `--memory` 定位它。两个值已相同就停止。

## 再复制值

确认允许把 `Actor` 当前值写入 `Peer` 后，另交一批。`--as` 名称只在本批有效，必须唯一且先定义后引用。

```jsonl
["get","--scene","Actor","--property","visible","--as","state"]
["set","--scene","Peer","--property","visible","--value","{\"$ref\":\"state\"}","--confirm"]
["get","--scene","Peer","--property","visible"]
```

`--value` 或 `--args` 中的单键对象 `{"$ref":"state"}` 取前一步绑定的完整值，保留布尔类型。JSONL 中需转义内部引号。逐行确认，缺确认整批不发，执行失败即停，已生效步骤不自动撤销。另用 `gda get --scene Peer --property visible` 对照本批首步值。此处只核对编辑态。

## 复杂参数与大输出

查 `gda call --args --help`、`gda tree --args --help`。方法与信号用位置数组，树遍历用对象。`--args` 与 `--args-file` 二选一。`set` 的 `--value` 直接接 JSON 值，字符串保留 JSON 引号。

例如把 `{"max_depth":2,"max_nodes":40}` 单独放入工作区允许的临时文件 `limits.json`，执行 `gda tree --scene . --args-file limits.json`。若 `data.value.truncated=true`，改从更小的子树查，不能断言未列出的节点不存在。核对参数文件来源和权限，勿含敏感信息，用后清理自建临时文件。

复杂参数也可经标准输入传给 `--args-file -`，如 `printf '%s' '{"max_depth":2}' | gda tree --scene . --args-file -`；批量步骤内禁用 `-`，标准输入已用于 JSONL。结果只需部分键时加 `--fields x,y`，如 `gda get --scene Actor --property position --fields x,y`；投影只保留对象命中键，缺失键省略，数组逐项投影，配合外部 `jq` 使用。
