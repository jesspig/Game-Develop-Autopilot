# 开题与建项

从仓库根目录运行，按创作起点选一条路。

- **续作**：已有工程路径就直接打开。需要找回作品时用 `bun run gda-dev-tools jam list --projects --json`，按名称和 `relative_path` 核对。先玩当前版本，保留已有进度。
- **随机主题**：运行 `bun run gda-dev-tools jam --json`，读取返回的 `intake_path` 下的 `GAMEJAM.md`。
- **指定主题**：用 `bun run gda-dev-tools jam list --json` 查题库，再用 `bun run gda-dev-tools jam --theme <主题ID> --json`。题库外的自定题按用户创意在指定工程或新建的普通 Godot 工程中开发。

已有题面可沿用。重复抽同一主题会改写该主题的待选题面，想保留这一抽就先建项。区分硬性约束与可自由舍弃的关键词、灵感。

## 把抽到的题变成独立作品

把示例中的 `THEME_ID` 换成本次返回的 `theme_id`，按作品命名。中文名另给英文短名。

```sh
bun run gda-dev-tools jam create --theme THEME_ID --name "借光" --slug borrowed-light --json
```

在返回的 `path` 开发，用 `project_file` 打开工程。开发前核对项目内的题面与抽题记录。普通工程默认未启用插件。使用 GDA 时，先确认目标与授权，按需运行 `bun run gda-dev-tools deploy --project <工程目录>`，核实插件已启用并连到该工程。
