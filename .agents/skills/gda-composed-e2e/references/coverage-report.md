# 覆盖汇总报告

使用 [coverage-report.template.md](../assets/coverage-report.template.md) 汇总结果，只汇总用例名与原因，不写工具总数、别名数、全目录覆盖率；报告只记录稳定结论，不贴完整命令输出。

落盘容器：报告与本轮证据统一写 `.handoff/e2e-report/<YYYY-MM-DD-HH-MM>/`（时间戳取本轮报告生成时刻）；写前确认 `.handoff/.gitignore` 内容恒为 `*`，缺失则创建，内容不符时不覆盖并在报告中记为缺口。报告生成后先做路径读回，确认落到本轮容器再进入覆盖汇总。

分层定性：导入结果、扩展加载（编辑器警告原文）、实例注册读回与业务执行分别记录，失败定位到层，不合并为单一启动失败。部署只用本轮构建经 devtools 落入沙盒的 `game-develop-autopilot` 插件，不用全局旧版安装命令写目标工程。
