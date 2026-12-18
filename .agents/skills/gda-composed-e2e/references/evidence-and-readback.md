# 开局与读回

- 首次运行 `bun run gda-dev-tools jam e2e --json`。已有沙盒先保留题面、`jam.json` 和证据，核实路径、用途及重置授权。仅停止本轮可控实例。加 `--reset` 会整目录重建，省略也会改写题面。不可重置则记阻塞。
- 新轮随机抽题。同题复测在重置时追加 `--theme <theme_id>`，对照原 `GAMEJAM.md`、抽样词和用例，标出差异。每轮从干净工程开始。
- 按抽题输出构建并部署本轮插件，直接使用同批 `gda --version` 核对过的 CLI。无头优先，启动编辑器时设 `GDA_FORCE_HEADLESS=1`。用 `gda driver list` 查后端，核对启动路径与注册实例。执行时限定 `--backend godot` 和 `--project <工程目录>`，多实例时改用 `--id <实例号>` 选定目标。先读基线，空工程允许尚无场景。
- 读 `gda commands --format json`、`gda --batch --help`，按现场目标追加帮助，如 `gda set --scene Player --property visible --help`。用 `list` 查成员。部署后禁止直接改工程文件。

## 观察结果

- 写前读基线，逐步核对授权与 `--confirm`，写后另发只读请求验证副作用。保留编辑器警告。`request_sent=false` 表示未发送，结果未知时只读核对，不重放。
- `--wait` 到期仍有任务就用 `gda task get ID --wait 5` 在同一实例查原任务，ID 取自 `data.task_id`。`watch` 只给快照。游戏会话用 `gda exec --runtime 0 --args '{"op":"session"}' --confirm` 发现，向实际会话发送输入。异步响应凭返回的请求号用 `gda get --runtime <请求号>` 轮询，完成时立即留证，结果只消费一次。
