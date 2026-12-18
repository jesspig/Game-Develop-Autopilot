---
type: wiki
title: "用户技能书契约"
description: "用户技能册的目录、文件构成、主文档键、体积预算、布局与内容禁则"
tags: [skills, contract]
timestamp: 2026-12-15T00:20:20+08:00
resource: docs/wiki/modules/skills.md
---

# 用户技能书契约

本页说明用户技能册的结构契约。各项计数以本页为准。

## 用户技能册目录名

用户技能册目录名共 7 册：`gda-bootstrap`、`gda-blender-modeling`、`gda-command-composition`、`gda-game-jam-delivery`、`gda-project-authoring`、`gda-runtime-verification`、`gda-safe-operations`。册名即契约标识，每册恰含一册主文档。各册正文内容不在本页钉定的范围内。

## 文件构成计数

用户技能树共 25 个文件，等于 7 个 `SKILL.md` 加 18 个 `references` 或 `assets` 下的 `.md` 文件。该计数不计本规格的任何文件。单册文件数上限的分配不在本页钉定的范围内。

## 每册主文档的键约束

每册的 `SKILL.md` 的 frontmatter 只含 `name` 与 `description` 两键，且 `name` 与目录名相等。缺键、多键、未闭合或中间空行均拦截。`description` 的长度上限不在本页钉定的范围内。

## 体积预算

单个文件载入量上限 2000 词，全树上限 24000 词，超限被守卫拦截。词量口径以守卫的计数函数为准，计数函数的分词规则不在本页钉定的范围内。

## 册内布局

册内只允许 `SKILL.md`、`references` 下 `.md`、`assets` 下 `.md` 三类路径，出现其他路径即拦截。引用层级深度不在本页钉定的范围内。

## 内容禁则

用户技能内容不得钉具体版本号字面量，不得钉仓库引用，不得出现已退役协议词与旧入口命令。该禁则仅扫描用户技能树。禁则的词表全集不在本页钉定的范围内。

## 维护侧技能隔离

维护侧目录仅见 5 个册名与 19 个文件，其正文不进入用户面，且不被用户技能引用。维护侧计数不计入用户树 25 个文件。维护侧正文不在本页钉定的范围内。

相关约定见[项目约定](../conventions.md)，总览见[项目总览](../overview.md)。
