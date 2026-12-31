# 逐层创建并保存

先在已有结构根下确认没有同名容器。查 `gda discover --format json`、`gda discover --action <name>` 与 `gda <action> --help`，核对父节点参数、字段类型、`dimensions`、`input_schema` 与 `confirmation`。空场景要先按目录允许的形态创建根并核实。

按目录确认门审阅后，逐层调用通用形态创建父子节点、设置初值并读回：

`gda <action> --backend NAME --instance ID --<dimension> TARGET --args JSON --confirm`

组合程序中的绑定名只在本轮有效；在 `--args` 中用单键 `$ref` 取得前一步结果，或用 memory handle 引用已返回的对象。参数中的引号让数值保持预期类型。逐项核对 `data.results` 与末步读回值。

- 收到延迟返回标识时，保持同一实例按目录取回规则续查。按 `data.results` 核对每步和末步结果；失败查 `error.results`，后续停步，已写内容不会自动回滚。先重读现场，勿整批重试。
- 历史操作与撤销同样以当前目录为准：先用 `gda discover --action <name>` 核对 `input_schema` 与 `confirmation`，审阅历史项归属与可撤销性后才执行。
- 独立执行只读调用复核结构与字段；保存前用 `gda <action> --help` 核对路径与覆盖影响，审阅确认后才落盘。检查磁盘内容、父路径和字段，另行验证运行时行为。这个例子就是交付形态：结构在场景树里可见，初值在检查器里可读，脚本只处理行为。
