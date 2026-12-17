# CLI 契约对比

用本地构建的 `gda` 检查帮助、机器可读语法、驱动、确认门和离线错误。采集和对比在隔离的空工程中运行。`golden_normalize.ts` 统一处理临时路径和时间戳。

## 核对输出

```sh
bun tests/cli/golden_compare.ts --exe build/debug/gda
```

Windows 使用 `build/debug/gda.exe`。退出码 0 表示一致，1 表示存在差异，2 表示用法或环境错误。

## 更新样本

确认协议发生预期变化后，执行 `bun tests/cli/golden_capture.ts --cli build/debug/gda`，再逐项审阅 `tests/data/cli_golden/` 中的输出、退出码与命令。离线样本无法验证引擎实际状态。

## 编辑器读回

执行 `bun tests/e2e/scene.ts <Godot可执行文件> build/debug`。测试在隔离工程里验证单步与批量执行、错误停步、保存和重开读回，最后对同一组读取交叉计时。
使用 Godot 4.8 .NET 及 .NET 10 SDK 时，可在构建目录参数后加 `--managed` 验证 C# 属性和方法。若 `dotnet` 不在 PATH 中，用 `DOTNET_EXE` 指定其可执行文件。
