# 视觉取证

## 何时允许 GUI

只有需要证明画面、布局、动画、UI 状态或窗口行为时才启动 GUI。普通运行验证不启动可见窗口，保持 headless-first。

## 取证步骤

1. 记录取证目标、期望画面和对比基线。
2. 按 `gda --help`、`gda discover --instances` 与 `gda discover --format json` 确认同一目标实例与当前动作目录，启动可见窗口并执行最小交互。
3. 截图或录像写入临时证据目录，路径只在本轮使用。
4. 用 `gda <action> --backend NAME --instance ID --<dimension> TARGET --confirm` 等只读调用回查状态，注明视觉证据与状态证据是否一致。

## 失败处理

- GUI 未启动：说明启动失败点，不把空图当证据；
- 取证权限失败：说明权限或平台限制；
- 目标不可见：说明遮挡、视口或窗口状态；
- 画面与状态证据不一致：同时记录两者，不单选有利证据。
