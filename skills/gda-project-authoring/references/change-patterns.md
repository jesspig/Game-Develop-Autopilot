# 场景、资源与脚本改动模式

## 场景与节点

1. `gda tree --scene <path> --format json` 记录结构基线。
2. 用 `set` 修改属性，或用已发现的 `call` 调用引擎方法。
3. `gda get --scene <path> --property <name> --format json` 读字段；必要时再取树确认父子关系。

节点父子关系变更后，要确认旧父节点、新父节点、节点自身路径与脚本绑定都仍正确。

## 资源

- 先查 `gda resource --resource --help`，确认加载风险后用 `gda resource --resource res://Theme.tres --confirm` 查看资源。
- 路径必须留在工程内。核对引用方，分清内存状态和磁盘内容。

## 脚本

- 用 `gda file --args --help` 查看文本读写格式。写入文件的参数用 `--args-file` 传递包含 `action` 与 `content` 的对象。
- 读写均需审阅后确认。写后用 `gda file --resource res://Player.gd --confirm` 读回，另查类名、挂载对象和引用路径。

## 几何做法选型

- 简单形体、原型灰盒：用原生基本体网格或 CSG 节点组合搭建；交付前把 CSG 转静态网格与碰撞体，不长期保留运行时 CSG。
- 程序化或参数化几何（地形高度场、管道、自定义形体）：用 SurfaceTool逐面构建 ArrayMesh，顶点色、UV 与材质随面赋予；大量重复实例用 MultiMesh 散布。
- 雕刻级网格、UV 展开、骨骼绑定：走 Blender 一次性脚本回路建模后导出 glTF，再在 Godot 侧导入核对比例与朝向。
- 调用形状以现场契约为准：先用 `gda list --class SurfaceTool --what methods` 查可用方法与参数，不凭本节记忆拼调用。

## 不做

- 不写死工具数、版本窗口、成员列表；
- 不用旧命令族或额外运行器；
- 不把构建输出、临时 JSON、截图快照当交付物。