# 场景、资源与脚本改动模式

所有示例中的 `<action>`、`<dimension>`、`<target>` 均为占位符：实际动作名、维度与参数必须从本轮 `gda discover --format json` 与 `gda <action> --help` 的 `input_schema` 读取，不硬编码具体动作或节点路径语法。

## 结构与字段

1. `gda <action> --backend NAME --instance ID --<dimension> TARGET --confirm` 记录结构基线。
2. 修改已有字段前，先按 `gda discover --action <name>` 查该字段的目标类型与确认门，再只读读取原值。审阅后用带 `--args` 的通用调用写入：

   `gda <action> --backend NAME --instance ID --<dimension> TARGET --args JSON --confirm`

3. 另发只读调用读回字段；必要时再取一次结构快照确认父子关系。

父子关系变更后，要确认旧父、新父、节点自身路径与脚本绑定都仍正确。从结构树开始：先确定层级，再逐层创建、设属性、挂脚本；交付后的结构应当一眼可读。

## 资源

- 先查 `gda discover --action <name>` 与 `gda <action> --help`，确认资源加载风险与 `confirmation`，再按目录读取资源。
- 路径必须留在工程内。核对引用方，分清内存状态和磁盘内容。

## 脚本

- 用 `gda <action> --help` 查看文本读写参数格式，写入内容只放 `input_schema` 允许的对象；已有文件须先读全文并审查差异，示例仅适合新建空脚本。
- 读写均需按目录确认门审阅后执行；写后按同一路径读回，另查类名、挂载对象和引用路径。
- 脚本挂在节点上只承载行为；可调数值用导出变量留在检查器，便于人类调整与审查。

## 几何做法选型

- 简单形体、原型灰盒：用原生基本体网格或 CSG 节点组合搭建；交付前把 CSG 转静态网格与碰撞体，不长期保留运行时 CSG。
- 程序化或参数化几何（地形高度场、管道、自定义形体）：用 SurfaceTool 逐面构建 ArrayMesh，顶点色、UV 与材质随面赋予；大量重复实例用 MultiMesh 散布。
- 精细网格、UV 展开、骨骼绑定：外部工具制作的网格以 glTF 等资源导入后，在 Godot 侧核对比例与朝向；制作方式不在本册范围。
- 调用形状以现场目录为准：先用 `gda discover --format json` 与 `gda <action> --help` 核对可用动作与参数，不凭本节记忆拼调用。
