# 交付清单

## 开工

- [ ] `gda --version` 已记录。
- [ ] `gda commands --format json` 显示 `surface=composed`、`aliases=[]`。
- [ ] `gda driver list/describe/status` 已确认；`--backend godot` 已固定。

## 开发

- [ ] 目标、验收条件、非目标已写清。
- [ ] 所有发现通过 `gda list --docs` 或反射，不写死成员名。
- [ ] 复杂参数用 `--args-file`，临时文件已清理。
- [ ] 高风险调用有审阅与 `--confirm`；`confirmation_required` 分支已处理。

## 验证

- [ ] headless 路径已验证；GUI 仅在视觉取证时启动。
- [ ] 关键写入有 read-back； job/watch 到终态。
- [ ] 大输出已裁剪，只保留结论字段。

## 收尾

- [ ] 交付物路径与运行步骤明确。
- [ ] 失败分类与残留风险列出。
- [ ] 不提交临时产物、日志、截图快照或轨迹文件。
