# 松开方向键后角色仍在移动

## 先区分两个现场

用 `gda tree --scene .` 定位编辑场景中的 Player。用 `gda list --scene Player --property velocity` 确认角色是否有速度属性。审阅后用 `gda watch --scene Player --confirm` 获取单次编辑器快照。游戏中的速度和输入要从运行实例取证。

按项目已有方式启动或连接调试会话。用 `gda exec --runtime --help` 核对 `local_ops` 和 `game_ops`，用 `gda get --runtime --help` 查取回规则。无游戏桥时改用项目测试或日志，明确标出拿不到的输入状态。

## 识别会话并检查动作

以下为 Bash 示例。先在目标编辑器上查询会话，`0` 是发现时填入的非负编号。确认连接后，把 `SESSION_ID` 换成实际会话号，`move_right` 换成项目输入映射中的动作名。每次执行前审阅并单独确认。

```sh
gda exec --runtime 0 --args '{"op":"session"}' --confirm
gda exec --runtime SESSION_ID --args '{"op":"input_status","action":"move_right"}' --confirm
gda get --runtime REQUEST_ID
```

- `session` 本地完成，直接看 `data.value`。若外层 CLI 任务尚在排队或运行，先用 `gda task get ID --wait 5` 查原任务。
- `input_status` 返回 `data.value.pending=true` 时，把正整数 `data.value.request_id` 填进 `REQUEST_ID`。仍未完成就限时查同一请求。终态只取一次，立即保留 `data.value.result` 中的动作状态与物理帧。
- 按住和松开后分别提交一次状态查询，各自取回结果。比对 `pressed` 从真变假、`physics_frame` 推进及 `paused`。用同帧附近的游戏日志或测试对照速度变化，单次松开状态无法证明角色已经停下。

复杂参数用 `--args-file` 替代 `--args`，只放参数对象。执行脚本前审阅全部代码与作用对象。调用方法前反射签名，`call` 的参数文件放位置参数数组。

## 用户工程单元测试与日志取证

写测试前先用 `gda tree --scene .`、`gda list --scene <节点> --what properties` 与 `gda get --scene <节点> --property <属性>` 探测真实成员；复杂探测用 `gda --batch`，托管对象加 `--managed` 并逐条确认。不凭猜测写属性名或信号名。

用 `gda test init` 安装运行时，再以 `gda test discover` 核对清单、`gda test run` 执行。失败时按报告里的用例 ID 与 `shard` 到 `.gda/logs/` 检索分片日志，再用 `gda log tail --help` 查检索参数，按 run_id、request_id、task_id、trace_id 关联命令事件（CLI 操作日志以 run_id 标识每次运行）；编辑器、调试器与插件日志同样按 request_id、task_id、trace_id 交叉定位。导出期锁生效时测试会被拒绝，等导出完成后重试。
