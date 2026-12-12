# 构建模式

## 场景与节点

1. `gda tree --scene <path> --format json` 记录基线。
2. `gda set --scene <path> --property <name> --value <v> --confirm` 或经 `gda call` 调用已发现的方法。
3. `gda get --scene <path> --property <name> --format json` 读回；必要时再取树确认父子关系。

## 资源与脚本

- 资源创建、修改、保存用 `gda resource` 或 `gda file` 组合，路径必须规范化并留在工程内。
- 脚本内容较大时用 `--args-file` 传 JSON 参数对象；不把长脚本文本塞进命令行。
- 修改后通过 `gda list --resource <path>` 或内容读取确认；引用变更要回查引用方。

## txn 的使用

多步且相互依赖的改动用 `txn`：先写清每一步的期望状态，再执行；任一步失败都停止并报告当前状态，不继续盲写。

## 不要做

- 不写死工具数量、版本窗口或固定成员列表。
- 不用旧命令族或额外运行器；只用当前 `gda` 组合式命令面。
- 不把构建过程输出、临时 JSON、截图快照当交付物提交。
