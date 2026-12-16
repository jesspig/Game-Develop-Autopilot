# 调用构造与 args-file

## 动词与维度选择

从 `gda commands --format json` 读取动词、定位维度与参数 schema。选择顺序：先用最小只读动词 `get/list/tree` 建立基线，再用写动词 `set/resource/file/call/signal/exec/txn` 实施，最后用只读动词读回。

不要把现场契约中的维度名翻译成自定义别名；不要沿用旧工具名、旧命令族或别名映射。

## args-file 适用条件

用 `--args-file <path>` 当：

- 参数是嵌套 JSON 对象或数组；
- 脚本文本、属性集合、输入事件等值会显著拉长命令行；
- 需要复用同一参数结构做预览与确认后提交。

不用 args-file 当：

- 参数只是单个标量；
- 文件来源未知或包含密钥/令牌/PII；
- 临时文件无法放进工作区临时目录并在调用后删除。

args-file 只放 JSON 对象。调用前核对文件路径、字段范围与权限；调用后删除临时文件。

## process 工具参数

`gda call --process <tool>` 的 `--args` 必须是扁平 JSON 对象；`--args-file` 同样放 JSON 对象，字段会补充或覆盖 `--args` 的字段。参数名与结构以当前工具契约为准，不写死。

## 确认门提交形状

高风险写先不带 `--confirm`；审阅目标、字段、值与影响面后补 `--confirm` 重发同一调用；非交互场景停止，不自行补确认。

## 退出检查

- 输出是 `--format json` 结构，且已按需要裁剪；
- 目标、参数、影响面与确认状态可复核；
- 临时 args-file 已清理。
