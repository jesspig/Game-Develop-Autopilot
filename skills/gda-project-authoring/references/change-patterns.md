# 场景、资源与脚本改动模式

## 场景与节点

1. `gda tree --scene <path> --format json` 记录结构基线。
2. 例如修改已有按钮文案，先用 `gda list --scene Start --property text` 确认类型，再用 `gda get --scene Start --property text` 读取原值。审阅后在 Bash 执行 `gda set --scene Start --property text --value '"开始"' --confirm`。
3. `gda get --scene Start --property text` 读字段；必要时再取树确认父子关系。

节点父子关系变更后，要确认旧父节点、新父节点、节点自身路径与脚本绑定都仍正确。

从节点树开始：先确定层级，再逐层创建、设属性、挂脚本；交付后的节点树应当一眼可读。

## 资源

- 先查 `gda resource --resource --help`，确认加载风险后用 `gda resource --resource res://Theme.tres --confirm` 查看资源。
- 路径必须留在工程内。核对引用方，分清内存状态和磁盘内容。

## 脚本

- 用 `gda file --args --help` 查看文本读写格式。写入文件的参数用 `gda file --resource res://Player.gd --args-file write.json --confirm`，参数文件放在允许范围内，仅写入 `{"action":"write","content":"extends Node\n"}` 这样的对象。示例仅适合新建空脚本，已有文件须先读全文并审查差异。
- 读写均需审阅后确认。写后用 `gda file --resource res://Player.gd --confirm` 读回，另查类名、挂载对象和引用路径。
- 脚本挂在节点上只承载行为；可调数值用导出变量留在检查器，便于人类调整与审查。

## 几何做法选型

- 简单形体、原型灰盒：用原生基本体网格或 CSG 节点组合搭建；交付前把 CSG 转静态网格与碰撞体，不长期保留运行时 CSG。
- 程序化或参数化几何（地形高度场、管道、自定义形体）：用 SurfaceTool 逐面构建 ArrayMesh，顶点色、UV 与材质随面赋予；大量重复实例用 MultiMesh 散布。
- 精细网格、UV 展开、骨骼绑定：外部工具制作的网格以 glTF 等资源导入后，在 Godot 侧核对比例与朝向；制作方式不在本册范围。
- 调用形状以现场契约为准：先用 `gda list --class SurfaceTool --what methods` 查可用方法与参数，不凭本节记忆拼调用。
