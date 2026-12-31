# 同步两个目标的状态

先按当前目录确认存在读取与写入动作，并核对目标对象的现有状态与可恢复性。把待覆盖的原值记作恢复依据。

## 先读基线

读取当前动作目录与确认规则：

`gda discover --format json`
`gda <action> --help`
`gda <action> --backend NAME --instance ID --<dimension> TARGET --confirm`

逐项检查统一信封中的 `ok`、`data` 与 `error`。若首步返回可用于后续引用的对象标识或 memory handle，按目录 `input_schema` 在下一步绑定；两个值已相同就停止，不做无意义写入。

## 再复制值

确认允许把源目标当前值写入目标对象后，另提交一次调用。程序组合中的绑定名只在本轮有效，必须唯一且先定义后引用；在 `--args` 中使用单键 `$ref` 引用前一步结果，保留原值类型。

`gda <action> --backend NAME --instance ID --<dimension> TARGET --args JSON --confirm`

按目录 `confirmation` 逐项审阅后才给 `--confirm`，缺确认不提交，执行失败即停，已生效步骤不自动撤销。另发一次只读调用对照本批首步值；只核对同一目标，不把编辑器态结论套用到运行态。

## 复杂参数与大输出

先用 `gda <action> --help` 查 `input_schema`，复杂参数通过 `--args` 传入或放入允许的临时参数文件，二者二选一。参数文件放在工作区允许范围内，核对来源与权限，勿含敏感信息，用后清理自建临时文件。大输出按目录支持的裁剪选项缩小范围，或改从更小的目标查；若 `data.value.truncated=true`，不能断言未列出的内容不存在。输出只需部分键时按目录允许的字段投影选项裁剪，避免把完整记录带入上下文。
