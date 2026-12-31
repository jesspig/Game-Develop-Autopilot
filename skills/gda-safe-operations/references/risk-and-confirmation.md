# 逐步确认：隐藏两个调试标记

假设已核实当前目标的 `DebugMarker` 与 `HitboxPreview` 对象都有可见性字段。先按本轮目录读取两个对象的旧值：

`gda discover --format json`
`gda discover --action <name>`
`gda <action> --backend NAME --instance ID --<dimension> TARGET --confirm`

已隐藏的对象跳过。查 `gda <action> --help` 对照 `dimensions`、`input_schema` 与 `confirmation`；只有两项修改都已获准且目录确认门要求时，才逐项提交写入：

`gda <action> --backend NAME --instance ID --<dimension> TARGET --args JSON --confirm`

- 不能在外层统一放行。任一必需确认缺失，整组不发送。缺确认不能用作通用预览。
- 写入前可先加 `--dry-run` 只检语法、目标格式与确认门；只检不连接编辑器、不产生写入，未确认写步骤仍返回退出码 4，不能视为确认或绕过确认。
- 执行后分别重查原字段。即使读回值为 `false` 也要检查每步的 `ok`。这里只改编辑态，保存场景会连同其他待保存改动一起写入，需另核范围。
- 对进程控制、代码执行、运行期信号、取消任务和导出，另外核实受影响的实例、接收方、文件和产物。遇到导出期拒绝时停止，不绕过保护。
- 用户工程的单元测试同样受导出期锁保护：导出开始时锁文件生效，导出期拒绝执行并等待结束后重试；测试工具默认只读，不自动改动用户工程配置文件。
