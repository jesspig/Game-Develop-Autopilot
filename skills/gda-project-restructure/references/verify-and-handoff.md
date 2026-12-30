# 转换例与交接

## 一个转换例

假设脚本在入口处创建按钮、写文案并连接点击。重组后场景树里应直接看到 `CanvasLayer` → `Panel` → `Button`：按钮文案在检查器里可读可改，脚本只剩点击处理。

用 `gda create --class CanvasLayer --args --help` 核对父节点参数，按 `gda --batch --help` 的 JSONL 形态逐层创建；`--as` 在本批内绑定前一步结果，`--confirm` 逐步给出。写后用 `gda get --scene HUD/Button --property text` 读回，再用 `gda save --scene res://Main.tscn --confirm` 落盘。

## 逐项验证

- 编辑态：对照落地清单逐项读回节点、初值与挂载脚本；用 `gda tree --scene .` 确认层级可见，不靠脚本在运行时补齐。
- 运行态：用项目已有方式跑一次，对照转换前的行为记录；需要看画面或窗口行为时再取视觉证据，普通验证保持 headless-first。
- 复杂参数：用 `--args-file` 放工作区允许的临时文件，用后清理；大输出先用 `gda tree --args --help` 限幅，不据截断结果断言节点不存在。
- 延迟返回：收到 `data.task_id` 用 `gda task get ID --wait 5` 在原实例续查；`gda watch --scene . --confirm` 只取一次快照，不能证明任务完成。

## 失败分类

先看 `error.code`、`error.request_sent`。用法错查后置帮助，环境错查实例与后端，`CONFIRMATION_REQUIRED` 且 `request_sent=false` 表示未发出、不自动补确认；业务错读回受影响步骤，状态不明按 unknown 查原任务，不整批重放。

## 交接

报告重组前后节点树对照、已搬项与未搬项、运行验证结论（成功 / 失败 / 未测），以及人类接手时需要改哪个节点或检查器字段。
