---
name: gda-blender-modeling
description: "在 Blender 中建模并导出资产到 Godot；新建模型、改几何或材质、从 Blender 导出资源时使用；只用一次性脚本驱动 Blender，不启动常驻后端，不负责 Godot 场景内操作。"
---

# Blender 建模与资产导出

用本册在 Blender 里建模型并把资产导出到 Godot。本册不改 GDA 命令面：Blender 侧没有常驻后端，每个建模步骤都是一次性脚本，跑完即弃，脚本不入库。

工作回路：生成脚本 → 后台模式执行 → 保存回 .blend → 渲染预览 → 看图修正 → 导出 glTF。

## 开工清单

1. 先运行 `blender --version` 确认可执行文件与版本基线不低于 Blender 5.2 LTS 系列；版本或参数与现场不一致就停下报告，不按记忆写命令。
2. 为当前资产准备工作副本：复制为带步号的新 .blend，不在不可回滚的原文件上直接改。
3. 写本步脚本到临时目录，脚本只做本步一件事，末尾统一含保存与关键断言输出。
4. 后台模式执行脚本，读取退出码与标准输出；失败先回滚到工作副本，不覆盖上一步成果。
5. 渲染低成本预览图并查看；构图、比例、穿模有问题就改脚本重跑本步。
6. 验收后导出 glTF 并记录导出路径与参数，供 Godot 侧导入核对。

## 铁律

- 脚本只放临时目录，用完删除；不把生成脚本写进项目文档或仓库。
- 每步留备份 .blend；失败只回滚一步，不在原文件上连环试错。
- 不臆造类名、算子名与属性名；先用脚本打印现场数据结构再写。
- 后台模式没有窗口上下文：优先数据层 API 与 bmesh，避开依赖当前区域的算子；确需上下文算子先用临时上下文覆盖，不行就换数据层做法。
- 参数与版本细节以现场帮助输出与当前版本 API 文档为准，不把某个版本的枚举值写死；脚本开头先断言关键 API 存在。

## 退出条件

- .blend 工作副本已保存且可重新打开；
- 预览渲染图已查看，构图与比例结论已记录；
- 导出文件存在且路径、格式记录完整；
- 临时脚本与中间预览已清理或归入任务临时目录。

## 详细资料

- 启动拼法、备份与失败回滚读 [loop-and-launch.md](references/loop-and-launch.md)。
- 后台模式上下文、求值与活动对象处理读 [background-patterns.md](references/background-patterns.md)。
- 网格、修改器、几何节点、材质的 API 选型读 [modeling-api-map.md](references/modeling-api-map.md)。
- 预览渲染判据与 glTF 导出对接读 [render-verify-export.md](references/render-verify-export.md)。
