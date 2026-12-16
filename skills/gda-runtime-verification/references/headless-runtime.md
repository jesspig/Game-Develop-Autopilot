# Headless 运行验证

## 默认路径

场景、脚本、资源与启动逻辑验证优先 headless；不主动弹出编辑器窗口。

## 只读观察

- 日志用 `gda list --logs` 或对应只读入口；游戏运行态只读工具（状态、UI、证据/截图、游戏日志）用 `gda call --process <tool> --args '<扁平参数 JSON 对象>' --confirm`；
- 监控值用 `gda list --monitor`；
- 调试状态用 `gda list --debugger`；
- 不确定成员先反射，不猜参数。

## 驱动运行

- `gda exec`、`gda call` 只调用已发现的能力；
- 复杂参数用 `--args-file`；
- 高风险启动/停止、代码执行、进程操作要先审阅再加 `--confirm`；
- 运行状态用只读动词读回。

## 读回

停止、输入释放、状态切换后都要再读一次日志、监控或运行状态。没有读回就不能写“已验证”。
