---
name: gda-game-jam-delivery
description: "用 GDA 在限时内交付最小可玩版本并收尾验收；仅当用户自有工程的限时交付、砍范围或收尾时使用，不维护仓库内演练资产与任务书。"
---

# 限时交付

目标是在时限内交付可运行、可说明、可复核的最小闭环。

## 时间盒

1. 入口：`gda --version`、`gda commands --format json`、`gda driver list/describe/status/use`，确认组合面与后端。
2. 定范围：写一句话目标、三条验收条件、明确不做项。
3. 构建：最小场景、资源、脚本；复杂参数走 `--args-file`。
4. 验证：headless 验证；只有视觉必需时取证。
5. 安全：高风险改动审阅、确认、读回。
6. 收尾：整理证据路径、已知问题、下一步；不把临时输出写进仓库文档。

## 交付最小集

- 可运行工程或明确的可复现启动步骤；
- 关键路径 read-back 证据；
- 运行验证结论（成功/失败/未测）与视觉证据（如有）；
- 失败分类记录：usage、environment、confirmation、business、unknown 各自如何处理。

## 取舍规则

- 时限不足时缩小功能，不跳过身份校验、read-back 与安全门。
- 不追求全工具目录覆盖；按本轮任务需要选择动词 × 定位维度 × 能力路径。
- `watch` 是计时器而非任务句柄；用只读动词读回结果后才写“已完成”。
- 大输出裁剪后记录结论；不把日志全文塞进报告。

## 详细资料

- 时间盒、范围裁剪、不可跳过项读 [scope-and-timebox.md](references/scope-and-timebox.md)。
- 收尾报告填写 [delivery-report.template.md](assets/delivery-report.template.md)；只写稳定结论、证据路径、未测项与残留风险，不贴临时输出。
