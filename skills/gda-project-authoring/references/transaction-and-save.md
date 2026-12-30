# 新建计分栏并保存

在已有场景根下添加 `HUD/Score`。用 `gda tree --scene .` 确认没有同名 HUD。查 `gda create --class CanvasLayer --args --help` 和 `gda list --class Label --property text` 核实父节点参数和文本类型。空场景要先省略 `parent` 创建根并核实。

查 `gda --batch --help`，审阅后将以下 JSONL 送入 `gda --batch` 的标准输入。全局选项放在外层，每行是一步的字符串数组，各写入步单独确认。

```jsonl
["create","--class","CanvasLayer","--args","{\"parent\":\".\",\"name\":\"HUD\"}","--as","hud","--confirm"]
["create","--class","Label","--args","{\"parent\":{\"$ref\":\"hud\"},\"name\":\"Score\"}","--as","score","--confirm"]
["set","--memory","score","--property","text","--value","\"0\"","--confirm"]
["get","--memory","score","--property","text"]
```

`--as` 在本批内命名结果。`parent` 中的单键 `$ref` 取得前一步的完整值，含路径和对象 ID。`--memory score` 按 `object_id` 找到新标签。`--value` 中的引号让零保持字符串类型。

- 收到普通任务回执且仍在等待时，用 `gda task get ID --wait 5` 在原实例续查。按 `data.results` 核对每步和末步文本。失败查 `error.results`，后续停步，已写内容不会自动回滚。先重读现场，勿整批重试。
- 用 `gda txn --args --help` 查历史操作，审阅后用 `gda txn --scene . --confirm` 查看状态。撤销前确认历史项归属与可撤销性。
- 独立执行 `gda get --scene HUD/Score --property text` 并复核树。查 `gda save --args --help`，核对路径与覆盖授权后才用 `gda save --scene res://Main.tscn --confirm`。检查磁盘场景中节点、父路径和文本，另行验证运行时计分。这个例子就是交付形态：节点在场景树里可见，文本在检查器里可读，脚本只处理计分行为。
