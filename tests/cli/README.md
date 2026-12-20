# CLI 行为测试

用本地构建的 `gda` 显式断言帮助、机器可读语法、驱动、确认门和离线错误的契约；测试依据功能规格，不保存历史输出快照。

## 编辑器读回

执行 `bun tests/e2e/scene.ts <Godot可执行文件> build/debug`。测试在隔离工程里验证单步与批量执行、错误停步、保存和重开读回，最后对同一组读取交叉计时。
使用 Godot 4.8 .NET 及 .NET 10 SDK 时，可在构建目录参数后加 `--managed` 验证 C# 属性和方法。若 `dotnet` 不在 PATH 中，用 `DOTNET_EXE` 指定其可执行文件。

运行时输入回归：`bun tests/e2e/runtime_input.ts <Godot可执行文件> build/debug`。测试在隔离工程里验证暂停时带 `duration_ms` 的按键、输入序列和鼠标点击按到期释放，恢复后不残留移动，并验证未暂停的定时输入不回归。
