# 测试体系说明

> 构建、运行和分层查询方法见下文。分层口径、注册计数与复算命令见 [测试体系与计数基线](../docs/wiki/tests.md)。

## 1. 概述

CLI 在 `src/cli/spec/` 将动词、目标和参数解析为 `InvocationPlan`。单步与批量计划都通过本地 IPC 的 `program.run` 提交给插件。插件独立预检所有步骤，再依次解析引用和执行。

- **单元层**（`unit`）检查解析、编解码和纯逻辑。
- **边界层**（`boundary`）检查非法参数、预算、超时和安全条件。
- **集成层**（`integration`）检查进程内协议、任务状态和错误响应。
- **守卫与脚本**检查工程约束、CLI 契约和文档示例。

上述测试可独立于 Godot 工程运行。实际场景写入、对象生命期、部分失败后的状态和持久化需要在隔离工程中另行验证。见[组合行为验收](../docs/wiki/tool_surface_baseline.md)和[计划执行](../docs/wiki/tool_base_design.md)。

## 2. 前置条件

| 依赖 | 说明 |
| ---- | ---- |
| CMake 3.28+ | 测试目标经根 `CMakeLists.txt` 的 `GDA_ENABLE_TESTS` 选项引入；该开关已固化在 `CMakePresets.json` 的 `base-debug`/`base-release` 基座（默认 ON）并经 `inherits` 下发给全部 4 个可执行 configure 预设，清理 `build/` 后重新配置自动恢复（裸 `cmake` 不带 preset 时默认 OFF） |
| Ninja（可选） | 构建生成器。有 ninja 时用 `debug`/`release`（更快）；无 ninja 时自动落到 `debug-portable`/`release-portable`（省略 generator，由 CMake 发现平台默认生成器），共用同一 `build/{debug,release}` 目录。`bun run gda-dev-tools` 各子命令自动选路，手动 `cmake --preset` / `ctest --preset` 须自己选对预设名 |
| C++ 编译器 | 优先探测 clang-cl 或 Clang，缺失时回退系统默认编译器（MSVC/GCC）；测试继承根配置 |
| googletest | `third_party/googletest` 子模块，随仓库检出：`git clone --recurse-submodules <repo>`，或 `git submodule update --init --recursive`；缺失即 configure 报错，不做网络回退 |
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
ctest --preset debug -R version_sync_guard
ctest --preset debug -R ApiTokenTest

# 集成层 gtest 直跑（--gtest_filter 排查最方便）
build\debug\tests\gda_integration_tests.exe
build\debug\tests\gda_integration_tests.exe --gtest_filter="ProgramIntegrationTest.*"

# CLI TS 单测
ctest --preset debug -L "cli_unit|cli_contract"
```

`bun run gda-dev-tools test` 等价于全量默认门，`bun run gda-dev-tools test --single <用例名>` 单跑；测试编排已收敛为无过滤 ctest（历史 `--l2`/`--all` 旗标随引擎轨删除）。

守卫脚本自带说明。注册与标签见 `tests/CMakeLists.txt`，运行时分层统计及最低数量检查见 [测试体系](../docs/wiki/tests.md)。

## 5. 引擎行为验收

真实编辑器行为的验收脚本为 `tests/e2e/scene.ts` 与 `tests/e2e/runtime_input.ts`，在隔离工程中执行；调用方式与选项见 [CLI 行为测试](cli/README.md)，契约对照见 [docs/wiki/index.md](../docs/wiki/index.md) 索引页所列页面。
