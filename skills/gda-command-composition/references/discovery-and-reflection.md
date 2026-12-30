# 渐进帮助与对象反射

先用 `gda --help` 选动词，再用 `gda list --help` 查看可用定位维度。跨动词查 `gda --property --help`，聚焦某个组合查 `gda list --property --help`。自动化读取 `gda commands --format json` 中的 `data.capabilities`，用 `ref_dimensions` 选定位方式，用 `members` 选成员，再查 `locator_overrides` 的特殊要求。对照 `args`、`confirm`、`confirm_refs` 和 `data.contract.local_flags` 补齐参数。按动词与定位维度取最小语法面时用 `gda commands --verb get --dimension scene`；返回只含命中动词、收窄的 `ref_dimensions` 与对应 `confirm`，未知动词或维度退出码为 3。

## 从类到实例

1. 要统计根的直接子节点，先用 `gda list --class Node --method get_child_count` 查方法。只有名称未知时才用 `gda list --class Node --what methods` 展开。
2. 用 `gda list --scene . --method get_child_count` 检查实例成员是否存在、接受哪些参数。
3. 确认对象与副作用后，用 `gda call --scene . --method get_child_count --confirm` 调用，再与 `gda tree --scene .` 的直接子节点数比较，先排除截断。反射可见不保证允许调用。

## 托管成员

访问 C# 节点前先查 `gda list --managed --help`，核对编辑中场景的节点路径。发现成员也须确认。审阅后用 `gda list --managed . --what properties --confirm` 查属性。若查到 `Health`，用 `gda get --managed . --property Health --confirm` 读取。托管读取必须指定 `--property`，以 `locator_overrides` 中该维度的限制为准。

## 目标选择

在工程目录外用 `--project` 指定工程。多个实例时改用 `--id`，已知端点时才用 `--socket`。一次只选一个目标。场景路径相对编辑中的场景根，不能据此判断独立游戏进程的状态。
