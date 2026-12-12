# 组合式调用基线

## 契约读取顺序

`gda --version` → `gda commands --format json` → `gda driver list` → `gda driver describe --backend godot` → `gda driver status` → 必要时 `gda driver use --backend godot`。

任一步失败都报告失败点，不用旧命令兜底。

## 信封与退出

- 成功看 `ok=true`、`data`、`meta`、`warnings`。
- 失败看 `error.code`、`message`、`retryable`、`request_sent`。
- `request_sent=false` 只说明请求未送达目标，不代表可以盲目重试；先按 usage/environment/confirmation/业务失败分类。
- 输出过大时用 `--format json` 配合过滤字段、`--tail`、`--cursor`、`--limit`；不要整段贴进上下文。

## 发现而非记忆

- `gda list --docs` 做诊断与文档发现。
- `gda list --class <name> --what methods` 之类调用通过反射取成员。
- `gda call ...` 作为通用逃生口，仅在组合动词不足以表达时使用。
- 复杂参数写进临时 JSON，用 `--args-file` 引用；不再拼长命令行。
