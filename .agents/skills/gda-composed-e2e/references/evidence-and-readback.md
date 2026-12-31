# 开局与读回

- 首次运行 `bun run gda-dev-tools jam e2e --json`。已有沙盒先保留题面、`jam.json` 和证据，核实路径、用途及重置授权。仅停止本轮可控实例。加 `--reset` 会整目录重建，省略也会改写题面。不可重置则记阻塞。
- 新轮随机抽题。同题复测在重置时追加 `--theme <theme_id>`，对照原 `GAMEJAM.md`、抽样词和用例，标出差异。每轮从干净工程开始。
- 按抽题输出构建并部署本轮插件，直接使用同批 `gda --version` 核对过的 CLI。无头优先，启动编辑器时设 `GDA_FORCE_HEADLESS=1`。用 `gda discover --instances` 核对环回登记与启动路径，以 `--backend` 与 `--instance` 唯一选定目标，按登记的 `backend` 区分 Godot 与 Unity 后端并分别留证；失效登记仅在需要时用 `gda discover --prune-stale` 显式清理。先读基线，空工程允许尚无场景。
- 读 `gda discover --format json`（或 `gda commands --format json`）与 `gda <action> --help`，按本轮目录的 `action × dimension × input_schema` 与 `confirmation` 校验单步和 `program.run` 组合程序。部署后禁止直接改工程文件。

## 观察结果

- 写前读基线，逐步核对授权与 `--confirm`，写后另发只读请求验证副作用。保留编辑器警告。`request_sent=false` 表示未发送，结果未知时只读核对，不重放。
- 默认等待到请求超时；若收到延迟返回标识，在同一实例按目录的取回规则续查，凭返回的请求号核对原任务，完成时立即留证，结果只消费一次。游戏会话与异步输入按本轮目录发现动作并发送，写后另发只读请求读回同一目标；`request_sent=false` 表示未发送，不盲重发。
