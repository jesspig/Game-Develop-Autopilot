# 渐进帮助与目录反射

先用 `gda --help` 看三段式入口，用 `gda discover --help` 查发现参数，用 `gda discover --instances` 核对 `.gda/instances` 中仅含 `127.0.0.1` 或 `::1` 的环回登记，再用 `gda discover --format json` 取当前实例目录根对象，核对 `cli_version`。后端通过 `capabilities.get` 自报 `action × dimension × input_schema` 动作目录，每轮重新发现，不缓存上轮目录，不硬编码动作名。

聚焦单个动作时用 `gda discover --action <name>` 或 `gda <action> --help`，读取 `description`、`dimensions`（含 `target_required`）、`input_schema` 与 `confirmation`。未知 action 返回错误码 `21`，未知 dimension 返回 `22`，目录外参数返回 `23`，目录或实例代次失配返回 `24`；遇到这些错误重新走三段式发现。

## 从目录到目标

1. 按 `dimensions` 三层绑定：先选动作，再选一个已声明维度，再按该维度的 `input_schema` 填目标与参数。一次只选一个目标，不凭记忆拼定位选项。
2. 用 `gda <action> --backend NAME --instance ID --<dimension> TARGET --confirm` 只读探测对象是否存在及其成员信息；反射可见不保证允许调用。
3. 有写副作用或目录标为 `confirmation` 必需时，审阅目标、参数与影响面后再加 `--confirm`；参数用 `--args` 携带，符合 `input_schema` 才能提交 `program.run`。

## 目标选择

环回登记以 `.gda/instances` 为准，用 `--backend` 与 `--instance` 唯一选定目标。多实例不要依赖默认选择；目标不明时只做只读诊断。`gda discover --prune-stale` 只在需要时显式清理失效登记，不自动改写注册表。编辑器态与运行态属于不同目标，不能互相代替取证。
