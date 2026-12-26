# 逐步确认：隐藏调试标记和碰撞范围

假设已核实当前场景的 `DebugMarker`、`HitboxPreview` 都有 `visible` 属性。用 `gda get --scene DebugMarker --property visible` 和 `gda get --scene HitboxPreview --property visible` 分别记录旧值。已隐藏的节点跳过。

查 `gda set --scene DebugMarker --property visible --help`，对照 `gda commands --format json` 的 `data.capabilities` 中的 `confirm` 和 `confirm_refs`。只有两项修改都已获准且都需要时，才把以下 JSONL 送入 `gda --batch` 的标准输入。

```jsonl
["set","--scene","DebugMarker","--property","visible","--value","false","--confirm"]
["set","--scene","HitboxPreview","--property","visible","--value","false","--confirm"]
```

- 不能在外层统一放行。任一必需确认缺失，整批不发送。缺确认不能用作通用预览。
- 写入前可先加 `--dry-run` 只检语法、目标格式与确认门；只检不连接编辑器、不产生写入，未确认写步骤仍返回退出码 4，不能视为确认或绕过确认。
- 执行后分别重查原属性。即使 `value=false` 也要检查每步的 `ok`。这里只改编辑态，保存场景会连同其他待保存改动一起写入，需另核范围。
- 对进程控制、代码执行、运行期信号、取消任务和导出，另外核实受影响的实例、接收方、文件和产物。遇到导出期拒绝时停止，不绕过保护。
- 用户工程的单元测试同样受导出期锁保护：导出开始时 `ExportGuard` 写入 `.gda/run/export.lock`，`gda test run` 在锁存在时直接拒绝，`gda test export-check` 经显式确认后才允许生成临时 PCK 枚举残留并写入 `.gda/testkit/` 指导；默认只读，不自动改动用户 `export_presets.cfg`、根 `.csproj` 与 `project.godot`。
