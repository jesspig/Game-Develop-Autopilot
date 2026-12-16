# 发现与反射

## 先看现场契约

`gda commands --format json` 是当前命令面的唯一契约来源；命令动词、维度、flag、action 以它为准。`gda list --docs` 用于诊断与文档入口，不用于替代命令契约。

## 反射路径

- `gda list --class <class> --what methods` 查类方法。
- `gda list --class <class> --what properties` 查属性。
- `gda list --singleton <name> ...` 查单例能力。
- `gda list --group <name> ...` 查分组能力。
- `gda list --monitor ...`、`gda list --logs ...` 查运行期诊断数据。

反射结果只用来构造调用，不写死到技能正文；类名、方法名、成员名必须来自当前工程与引擎版本。

## 目标选择

- 缺省按当前工作目录解析工程与存活实例；不在工程目录时用 `--project <path>` 指定工程。
- 多个存活实例时必须用 `--id <instance>` 消歧，不默认取首个；`--socket <path>` 只在明确知道端点时使用。
- `--id`、`--project`、`--socket` 三者互斥，一次调用只用其一。

## call 逃生口

`gda call ...` 用于组合动词无法表达、但已通过契约或反射确认存在的引擎能力。它不是默认入口。

- `gda call --scene <path> --method <method> --args ...` 或 `gda call --singleton <name> --method <method>` 走对象反射调用。
- `gda call --process <tool> --args '<扁平参数 JSON 对象>' --confirm` 将扁平参数对象直接分发到已注册工具，用于运行态工具面（状态、UI、输入、游戏内脚本、截图取证与游戏日志等）；复杂参数可放 `--args-file`。

使用前记录：发现来源、目标实例、参数结构、副作用、读回方式。

## 不要做

- 不猜测成员名或维度名；
- 不把一次反射结果当成所有工程都适用；
- 不用通用 `call` 绕过只读发现与确认门。
