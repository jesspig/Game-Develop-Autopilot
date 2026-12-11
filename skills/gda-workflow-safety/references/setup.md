# Setup

## 前置检查

```bash
gda list --docs --what manifest
```

Observe the setup state and the doctor report: it lists missing CLI, plugin or
runtime pieces with remediation codes.

## 操作：项目初始化

```bash
gda get --process plugin
gda get --singleton EditorInterface start --project <dir>
gda driver status --format json
```

`install plugin` adds the plugin and runtime to the current project. Add the C#
runtime with `--with-csharp-runtime`. `editor start` opens an editor for the
project directory; `status` confirms a live instance and its connection record.

## 操作：技能与插件

```bash
gda get --docs list
gda get --docs show <name> --skill-file <rel>
gda get --process skills --path <dir> --prune
gda get --process plugin --with-csharp-runtime
```

Skills are embedded in the CLI, so list and show work offline. Skill install
writes the books to an agent skills directory; `--path` overrides the target and
`--prune` removes retired books. Plugin install needs explicit acknowledgement
before managed files are replaced.

## 观察

```bash
gda get --singleton EditorInterface list
gda list --docs --what manifest
```

Check that the instance is live, the project path matches, and the installed
skill or plugin files reflect what you just wrote.

## 验证

```bash
gda list --monitor
gda list --docs --what manifest
```

## 失败分支

- No instance visible: start an editor, then re-read status. Never choose a
  listen port.
- Project pin and Godot binary disagree: pass the matching `--godot` path.
- Install refuses to replace managed files: review the target, then re-run with
  the force-install option reported by the command.
