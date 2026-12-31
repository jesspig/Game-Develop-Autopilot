# 转换例与交接

## 一个转换例

假设脚本在入口处创建按钮、写文案并连接点击。重组后场景树里应直接看到由外到内的容器与按钮：按钮文案在检查器里可读可改，脚本只剩点击处理。

所有动作名与维度从本轮目录读取：先 `gda discover --format json`、`gda discover --action <name>`，再用 `gda <action> --help` 核对 `dimensions`、`input_schema` 与 `confirmation`。逐层创建时按目录确认门审阅后给 `--confirm`，组合程序中的绑定名用 `$ref` 或 memory handle 引用前一步结果：

`gda <action> --backend NAME --instance ID --<dimension> TARGET --args JSON --confirm`

写后用只读动作读回字段，再按目录确认门落盘保存。

## 逐项验证

- 编辑态：对照落地清单逐项读回节点、初值与挂载脚本；用 `gda <action> --backend NAME --instance ID --<dimension> TARGET --confirm` 确认层级可见，不靠脚本在运行时补齐。
- 运行态：用项目已有方式跑一次，对照转换前的行为记录；需要看画面或窗口行为时再取视觉证据，普通验证保持 headless-first。
- 复杂参数：用 `--args` 或允许的临时参数文件，用后清理；大输出先按目录限幅，不据截断结果断言节点不存在。
- 延迟返回：收到延迟返回标识后按当前目录的取回规则在同一实例续查；快照类动作只取一次状态，不能证明任务完成。

## 失败分类

先看 `error.code`、`error.request_sent` 与退出码。用法错查 `gda <action> --help` 并重新发现目录，环境错查环回登记与实例，`CONFIRMATION_REQUIRED` 且 `request_sent=false` 表示未发出、不自动补确认；目录类错误码 `21`/`22`/`23`/`24` 表示需重新绑定目录或实例；业务错读回受影响步骤，状态不明按 unknown 查原任务，不整批重放。

## 交接

报告重组前后节点树对照、已搬项与未搬项、运行验证结论（成功 / 失败 / 未测），以及人类接手时需要改哪个节点或检查器字段。
