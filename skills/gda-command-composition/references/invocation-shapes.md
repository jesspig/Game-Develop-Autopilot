# 调用形状与恢复

## 组合形状

- 只读：`gda get --scene <path> --property <name> --format json`
- 写入：`gda set --scene <path> --property <name> --value <v> --confirm --format json`
- 反射：`gda list --class <name> --what methods --format json`
- 调用：`gda call --singleton <name> --method <method> --args-file <path>`
- 树：`gda tree --scene <path> --format json`
- 诊断：`gda list --docs --format json`
- 长任务：`gda watch <job-id> --format json`

## args-file

参数文件只放 JSON 对象，保持最小权限：不放密钥、不写仓库外路径、不复用未知来源文件。调用结束后删除临时文件；`--args-file` 本身不写盘。

## 大输出

先用 `--limit`/`--tail` 缩小；需要分段时用 `--cursor` 续读。只记录结论字段，不把完整输出贴进报告。

## 长任务

1. 记录 job id、目标实例、起始 cursor。
2. `gda watch <job-id> --cursor <cursor> --format json`，直到终态。
3. 读终态结果并做 read-back；超时只重连，不重启工作。
