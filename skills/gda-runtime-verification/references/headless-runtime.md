# Headless 运行验证

## 默认路径

场景、脚本、资源与启动逻辑验证优先 headless；不主动弹出编辑器窗口。

## 观察范围

先用 `gda tree --scene .` 检查编辑中的场景。用 `gda watch --scene --help` 查快照范围，审阅后用 `gda watch --scene . --confirm` 核对节点状态。另查游戏自身的日志或测试结果，避免把编辑器状态当作游戏行为。

## 驱动与读回

先用 `gda call --args --help` 和实例反射确认方法与签名。只调用已授权的能力，复杂参数用 `--args-file`。`exec` 执行代码前审阅整个函数体和作用对象。两者均须 `--confirm`。

## 游戏运行态

先查 `gda exec --runtime --help` 与 `gda get --runtime --help`。确认调试会话与代码内容后，用 `gda exec --runtime SESSION_ID --args-file runtime.json --confirm` 提交，参数文件只放例如 `{"code":"return 1"}` 的 JSON 对象。

用返回的 `request_id` 替换 `gda get --runtime REQUEST_ID` 中的占位符，不能填会话编号。仍在运行时限时轮询，终态结果只消费一次，立即记录所需字段。超时或断连不重复提交。

停止、输入释放、状态切换后再核对运行状态。未获得独立运行证据时报告缺口。