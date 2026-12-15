# 测试体系说明

> **本文件的定位**：程序化测试体系的**使用说明**（怎么构建、怎么跑、每层覆盖什么）。**全套数值的权威落点是 [docs/wiki/tests.md](../docs/wiki/tests.md) 的「数值核算总表」**——本文件不另立数值口径，出现不一致时以该页为准。

## 1. 概述

程序化测试按**测试性质**分三层 + 守卫与脚本项，全部**零引擎、零项目绑定**——`ctest --preset debug` 全绿不产生任何 Godot 进程。三层各带 ctest 标签，可用 `ctest --preset debug -L <label>` 单独执行：

- **单元层**（`gda_unit_tests`，标签 `unit`）：合法输入下的模块行为——纯逻辑、编解码、注册与查询，不触碰 Godot API；文件数/用例数见 [docs/wiki/tests.md](../docs/wiki/tests.md)「数值核算总表」。
- **边界层**（`gda_boundary_tests`，标签 `boundary`）：非法与极端输入下的确定性行为——参数校验、错误映射、预算与超时、门控与守卫；文件数/用例数见 [docs/wiki/tests.md](../docs/wiki/tests.md)「数值核算总表」。
- **集成层**（`gda_integration_tests`，标签 `integration`）：进程内契约测试——注入 `CommandQueue`（owner 为测试线程）与处理器表，经 `dispatch::call_handler` inline 路径驱动 `call.start`→`call.get` 任务与域工具，断言错误全串与响应形状；文件数/用例数见 [docs/wiki/tests.md](../docs/wiki/tests.md)「数值核算总表」。夹具与覆盖清单见 [docs/wiki/tests.md](../docs/wiki/tests.md) 的「集成层」章节。
- **回归属性**（跨载体）：各层基线断言承载——schema 基线、工具面动态枚举契约、错误全串契约、CLI wire 形状、skill 白名单；清单与更新 SOP 见 wiki「回归属性清单」小节。
- **守卫与脚本项**（ctest 常驻，标签 `guard` / `cli`）：源码守卫与脚本项，全部零构建依赖（读源码断言）；项数与构成见 [docs/wiki/tests.md](../docs/wiki/tests.md)「守卫测试」与 `tests/data/test_inventory_baseline.json`。

真实引擎行为的端到端验证**不在仓库基建内**：由 `e2e-loop` Agent 闭环在固定沙盒或任意 Godot 工程场地自然发生（工具调用随真实开发操作驱动），串起测试—分析—授权修复；工具面口径见 [docs/wiki/tool_surface_baseline.md](../docs/wiki/tool_surface_baseline.md) 与 `tests/data/tool_catalog_baseline.json`，测试数值口径见 [docs/wiki/tests.md](../docs/wiki/tests.md) 与 `tests/data/test_inventory_baseline.json`；语义蒸馏落点见 [docs/wiki/index.md](../docs/wiki/index.md) 索引页。

架构一句话：进程内 GDExtension（EditorPlugin），CLI 把组合动词解析为 `InvocationPlan`（`src/cli/spec/`），经 GCP 原生 IPC（令牌认证 + 长度前缀 JSON 帧）以 `api_call` 调用 `locator` / `method` / `args` / `confirm`，每条命令输出 JSON 信封；插件侧由 `src/tools/base/register_all.cpp` 的 registry（`build_registry`，经 `refresh_derived` 派生 dispatch 映射）分发。

## 2. 前置条件

| 依赖 | 说明 |
| ---- | ---- |
| CMake 3.28+ | 测试目标经根 `CMakeLists.txt` 的 `GDA_ENABLE_TESTS` 选项引入；该开关已固化在 `CMakePresets.json` 的 `base-debug`/`base-release` 基座（默认 ON）并经 `inherits` 下发给全部 4 个可执行 configure 预设，清理 `build/` 后重新配置自动恢复（裸 `cmake` 不带 preset 时默认 OFF） |
| Ninja（可选） | 构建生成器。有 ninja 时用 `debug`/`release`（更快）；无 ninja 时自动落到 `debug-portable`/`release-portable`（省略 generator，由 CMake 发现平台默认生成器），共用同一 `build/{debug,release}` 目录。`bun run gda-dev-tools` 各子命令自动选路，手动 `cmake --preset` / `ctest --preset` 须自己选对预设名 |
| clang-cl | 编译器（MSVC/GCC 自动回退，测试继承根配置） |
| googletest | `third_party/googletest` 子模块（commit `b514bdc898e2951020cbdca1304b75f5950d1f59`），随仓库检出：`git clone --recurse-submodules <repo>`，或 `git submodule update --init --recursive`；缺失即 configure 报错，不做网络回退 |
| Bun | 测试配置阶段即校验为必需（`tests/CMakeLists.txt` 的 `FATAL_ERROR`）；缺失即 configure 失败，无 SKIP 降级 |

## 3. 构建

```powershell
# 1. 配置（测试开关已固化在预设，无需传参；submodule 需已检出）
cmake --preset debug

# 2. 构建测试目标
cmake --build --preset debug --target gda_unit_tests gda_integration_tests
```

产物位于 `build/debug/tests/`（portable 预设多一层配置子目录）：

- `gda_unit_tests.exe` — 单元层，gtest 可执行文件
- `gda_integration_tests.exe` — 集成层，gtest 可执行文件（同时是单跑与 `--gtest_filter` 排查入口）

## 4. 运行

```powershell
# 全量默认门（单元 + 边界 + 集成 + 守卫 + CLI，ctest 注册口径见 wiki 数值总表）
ctest --preset debug

# 单跑（按用例名正则，如守卫或某个套件）
ctest --preset debug -R migration_guard
ctest --preset debug -R MetaToolsSuite

# 集成层 gtest 直跑（--gtest_filter 排查最方便）
build\debug\tests\gda_integration_tests.exe
build\debug\tests\gda_integration_tests.exe --gtest_filter="IntegrationHarness.*"

# CLI TS 单测
ctest --preset debug -L "cli_unit|cli_contract"
```

`bun run gda-dev-tools test` 等价于全量默认门，`bun run gda-dev-tools test --single <用例名>` 单跑；测试编排已收敛为无过滤 ctest（历史 `--l2`/`--all` 旗标随引擎轨删除）。

守卫脚本自带说明；注册与标签见 `tests/CMakeLists.txt`，计数见 `tests/data/test_inventory_baseline.json`，全套数值口径见 [docs/wiki/tests.md](../docs/wiki/tests.md)「数值核算总表」与「守卫测试」。

## 5. 引擎行为验收

真实编辑器行为的验收清单与迁移对照见 [docs/wiki/index.md](../docs/wiki/index.md) 索引页所列页面；验收以 `e2e-loop` 闭环在 example 场地执行，本仓库测试基建不承载引擎内断言。