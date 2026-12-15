---
name: gda-repo-change-gate
description: "GDA 仓库改动门禁；改源码、构建清单、测试或守卫前判定范围、越界与提交前验证；“改这个仓库”“提交前检查”时使用。"
---

# 仓库变更门禁

本册只服务本仓库维护，不服务全局安装的用户技能。任何写操作前先判定范围与必要性。

## 门禁步骤

1. 核对当前分支与任务授权，受保护分支先建主题分支、不直接改；列出预期改动路径与写作用域，任务外文件只报告、不改。
2. 判断不可逆动作：删除、覆盖未提交改动、外发消息需明确确认；查相邻约束（源清单登记、守卫、版本与文档是否需要同步），不擅自改无授权文件。
3. 执行最小改动；构建/测试/守卫结果与任务范围一并记录。
4. 提交只在明确要求时做；提交前展示范围与信息，门禁未过不提交。

## 硬规则

- 不把瞬时状态写进仓库文档或提交信息；不把命令输出、日志、覆盖率、基准结果当仓库产物提交。
- 已代码化项不复述：主线程纪律见 `main_thread_guard` 与 `agent_text_guard`，源表登记见 `source_manifest_guard`（对 `*_ops.cpp` 有 glob 例外），版本规则见 `version_sync_guard`；版本改动只按仓库版本规则执行，不自行改开发标记状态。

## 验证口径

用本轮实际运行结果的统计为准，不手抄历史数字。技能目录写入只限授权范围；文档、守卫、构建文件未授权不改。

细则见 [authorization-and-scope.md](references/authorization-and-scope.md) 与 [verification-and-commit-gate.md](references/verification-and-commit-gate.md)。
