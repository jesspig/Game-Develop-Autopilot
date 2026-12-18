# 渐进帮助与对象反射

先用 `gda --help` 选动词，再用 `gda list --help` 查看可用定位维度。跨动词查 `gda --property --help`，聚焦某个组合查 `gda list --property --help`。自动化读取 `gda commands --format json` 中的 `data.capabilities`，检查 `ref_dimensions`、`members`、`args`、`confirm`、`confirm_refs`。

## 从类到实例

1. 用 `gda list --class Node --what methods` 看类方法。
2. 用 `gda list --scene . --method get_child_count` 检查实例成员是否存在、接受哪些参数。
3. 确认对象与副作用后，用 `gda call --scene . --method get_child_count --confirm` 调用，再与 `gda tree --scene .` 比较。反射可见不保证允许调用。

## 托管成员

访问 C# 节点前先查 `gda list --managed --help`，核对编辑中场景的节点路径。发现成员也须确认。审阅后用 `gda list --managed . --what properties --confirm` 查属性。读取时必须指定 `--property`，以 `locator_overrides` 中该维度的限制为准。

## 目标选择

在工程目录外用 `--project` 指定工程。多个实例时改用 `--id`，已知端点时才用 `--socket`。一次只选一个目标。场景路径相对编辑中的场景根，不能据此判断独立游戏进程的状态。