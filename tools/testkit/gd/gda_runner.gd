extends Node

const GdaTestCaseScript = preload("res://addons/game-develop-autopilot/testkit/gda_test_case.gd")
const GdaCrossLangScript = preload("res://addons/game-develop-autopilot/testkit/gda_cross_lang.gd")

var _results: Array[Dictionary] = []

func _ready() -> void:
    var manifest_path: String = OS.get_environment("GDA_TESTKIT_MANIFEST")
    var result_path: String = OS.get_environment("GDA_TESTKIT_RESULT")
    if manifest_path.is_empty() or result_path.is_empty():
        _write_error(result_path, "missing GDA_TESTKIT_MANIFEST or GDA_TESTKIT_RESULT")
        get_tree().quit(2)
        return
    var manifest_text: String = _read_text(manifest_path)
    if manifest_text.is_empty():
        _write_error(result_path, "cannot read manifest: " + manifest_path)
        get_tree().quit(2)
        return
    var parsed = JSON.parse_string(manifest_text)
    if parsed == null or not parsed is Dictionary:
        _write_error(result_path, "invalid manifest JSON")
        get_tree().quit(2)
        return
    var tests: Array = parsed.get("tests", [])
    var gd_cases_file: String = OS.get_environment("GDA_TESTKIT_GD_CASES")
    var cs_cases_file: String = OS.get_environment("GDA_TESTKIT_CS_CASES")
    var cs_result_file: String = OS.get_environment("GDA_TESTKIT_CS_RESULT")
    if not gd_cases_file.is_empty():
        _run_gd_cases(gd_cases_file)
    if not cs_cases_file.is_empty() and not cs_result_file.is_empty():
        _run_cs_cases(cs_cases_file, cs_result_file)
    var out := {
        "schema_version": 1,
        "results": _results,
        "engine": Engine.get_version_info().get("string", ""),
        "csharp": ClassDB.class_exists("CSharpScript")
    }
    var f = FileAccess.open(result_path, FileAccess.WRITE)
    if f != null:
        f.store_string(JSON.stringify(out))
        f.close()
    get_tree().quit(0)

func _read_text(path: String) -> String:
    var f = FileAccess.open(path, FileAccess.READ)
    if f == null:
        return ""
    var text: String = f.get_as_text()
    f.close()
    return text

func _write_error(path: String, message: String) -> void:
    if path.is_empty():
        return
    var f = FileAccess.open(path, FileAccess.WRITE)
    if f != null:
        f.store_string(JSON.stringify({"schema_version": 1, "results": [], "error": message}))
        f.close()

func _run_gd_cases(cases_file: String) -> void:
    var text: String = _read_text(cases_file)
    for raw in text.split("\n", false):
        var parts: PackedStringArray = raw.split("|")
        if parts.size() < 3:
            continue
        var script_path: String = parts[0]
        var method_name: String = parts[1]
        var case_id: String = parts[2]
        var start: int = Time.get_ticks_msec()
        var script = load(script_path)
        if script == null:
            _append(case_id, "error", "cannot load script: " + script_path, "", 0)
            continue
        var instance = null
        if script is GDScript:
            instance = script.new()
        if instance == null:
            _append(case_id, "error", "script is not instantiable: " + script_path, "", 0)
            continue
        var test_case = instance if instance is GdaTestCaseScript else null
        if test_case != null and not test_case.skipped_reason.is_empty():
            _append(case_id, "skipped", test_case.skipped_reason, "", 0)
            _release(instance)
            continue
        if not instance.has_method(method_name):
            _append(case_id, "error", "missing method: " + method_name, "", 0)
            _release(instance)
            continue
        if test_case != null:
            test_case.before_all()
            test_case.before_each()
        instance.call(method_name)
        if test_case != null and not test_case.skipped_reason.is_empty():
            _append(case_id, "skipped", test_case.skipped_reason, "", Time.get_ticks_msec() - start)
            test_case.after_each()
            test_case.assert_no_leaks()
            test_case.after_all()
            test_case.cleanup()
            _release(instance)
            continue
        if test_case != null:
            test_case.after_each()
            test_case.assert_no_leaks()
            test_case.after_all()
            test_case.cleanup()
            var failures: Array[Dictionary] = test_case.assertions.failures
            if not failures.is_empty():
                var messages: Array[String] = []
                for item in failures:
                    messages.append(str(item.get("kind", "assert")) + ": " + str(item.get("message", "")))
                _append(case_id, "failed", "; ".join(messages), "", Time.get_ticks_msec() - start)
            else:
                _append(case_id, "passed", "", "", Time.get_ticks_msec() - start)
        else:
            _append(case_id, "passed", "", "", Time.get_ticks_msec() - start)
        _release(instance)

func _run_cs_cases(cases_file: String, result_file: String) -> void:
    var cs_script = GdaCrossLangScript.load_csharp_script("res://addons/game-develop-autopilot/testkit/GdaCSharpRunner.cs")
    if cs_script == null:
        for raw in _read_text(cases_file).split("\n", false):
            var parts: PackedStringArray = raw.split("|")
            if parts.size() >= 3:
                _append(parts[2], "skipped", "C# runtime unavailable (standard Godot build)", "", 0)
        return
    var holder: Node = Node.new()
    holder.set_script(cs_script)
    if not holder.has_method("RunCases"):
        holder.free()
        for raw in _read_text(cases_file).split("\n", false):
            var parts: PackedStringArray = raw.split("|")
            if parts.size() >= 3:
                _append(parts[2], "error", "C# runner failed to attach: check assembly name matches project name", "", 0)
        return
    holder.call("RunCases", cases_file, result_file)
    holder.free()
    for raw in _read_text(result_file).split("\n", false):
        if raw.strip_edges().is_empty():
            continue
        var item = JSON.parse_string(raw)
        if item is Dictionary:
            _results.append(item)

func _release(obj: Object) -> void:
    if obj != null and not (obj is RefCounted) and is_instance_valid(obj):
        obj.free()

func _append(id: String, status: String, reason: String, stack: String, duration_ms: int) -> void:
    _results.append({
        "id": id,
        "status": status,
        "reason": reason,
        "stack": stack,
        "duration_ms": duration_ms
    })
