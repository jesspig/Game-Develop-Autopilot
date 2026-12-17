# 批量计划、撤销与保存

先用 `gda --batch --help` 确认格式。把已审阅的相关步骤作为 JSONL 送入 `gda --batch`，只在目标工程、节点名和影响范围明确后执行。下面的示例在已有场景根下新建空节点，隐藏并读回。

```jsonl
["create","--class","Node2D","--args","{\"parent\":\".\",\"name\":\"Preview\"}","--as","preview","--confirm"]
["set","--memory","preview","--property","visible","--value","false","--confirm"]
["get","--memory","preview","--property","visible"]
```

执行失败时核对已完成步骤与现场状态。后续步骤停止，先前写入不会自动回滚。不要整批重试。

用 `gda txn --args --help` 查编辑器历史操作。`gda txn --scene . --confirm` 查看撤销和重做状态。撤销或重做前核对最近历史项归属，不假设所有写入都能撤销。

独立检查节点树、属性和引用后，再用 `gda save --args --help` 核对保存路径。首次保存或另存前检查覆盖风险，审阅后用 `gda save --scene res://Main.tscn --confirm`。核实磁盘文件并重新读回内容。