# Safety

## 前置检查

```bash
gda list --class <tool> --what methods
```

Read side effects and required arguments before any high-risk call. The
high-risk classes are `destructive`, `process`, `code_execute` and
`game_runtime`; each is a stop-and-review signal, not a formality.

## 确认门禁

```bash
gda call --method <method> --args '<json>' --confirm
```

A high-risk command does not execute without confirmation. It returns this
envelope instead:

```json
{
  "schema_version": 1,
  "ok": false,
  "command": "tool.call",
  "data": null,
  "error": {"code": "confirmation_required", "message": "requires --confirm", "retryable": false, "request_sent": false},
  "meta": {},
  "warnings": []
}
```

`request_sent` is false: nothing reached the editor. Review the printed summary
of tool, target, risk and arguments, then re-run the same command with
`--confirm`. In a non-interactive session a missing `--confirm` stops the
command. Never bypass the gate by switching to another tool or an alias.

## 覆盖与破坏性动作

```bash
gda list --docs --what manifest --path <from> --to <dest> --confirm
gda list --docs --what manifest --path <from> --to <dir> --confirm
gda exec --script --path <path> --confirm
gda watch --stop --confirm
gda txn --rollback --confirm
```

Rename, move, delete, stopping the game and cancelling a job are high risk and
require `--confirm`. Reloading a scene with unsaved changes needs
`discard_unsaved=true` plus `confirm=true` in the tool arguments; overwriting a
save target needs `overwrite=true` plus `confirm=true`; resource copy overwrite
needs `overwrite=true` plus `confirm=true`. Editing a node with `action=replace`
and trashing a file with `action=trash` both require `--confirm` on the tool
call.

## 观察

```bash
gda list --docs --what manifest --path <path>
gda list --docs --what manifest --path <path> --dest <dir>
gda get --scene --what properties
gda list --resource --what properties --path <path>
```

## 验证

After every write, read the target back and compare it with the intent.
Confirm each high-risk item one by one inside a batch; never bulk-confirm a list
you have not reviewed.

## 失败分支

- Result unknown: do not resend the side-effecting call. Read the state back
  first.
- Missing `--confirm` (exit 4): the CLI printed the risk summary and sent no
  request. Review the tool, target and arguments, then retry with `--confirm`.
- No human prompt exists: `--confirm` is the Agent self-check declaration, not
  an interactive approval gate.
