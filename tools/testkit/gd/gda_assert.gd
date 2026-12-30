class_name GdaAssert
extends RefCounted

var failures: Array[Dictionary] = []
var fatal: bool = false
var error_sink: Array[String] = []

func _record(ok: bool, kind: String, expected_value, actual_value, message: String, is_fatal: bool = false) -> bool:
    if ok:
        return true
    var detail: String = message
    if detail.is_empty():
        detail = kind + " expected " + str(expected_value) + " got " + str(actual_value)
    else:
        detail = detail + " (expected " + str(expected_value) + ", got " + str(actual_value) + ")"
    failures.append({
        "kind": kind,
        "expected": str(expected_value),
        "actual": str(actual_value),
        "message": detail
    })
    if is_fatal:
        fatal = true
    return false

func eq(actual, expected, message: String = "", is_fatal: bool = false) -> bool:
    return _record(actual == expected, "eq", expected, actual, message, is_fatal)

func fatal_eq(actual, expected, message: String = "") -> bool:
    return eq(actual, expected, message, true)

func ne(actual, expected, message: String = "", is_fatal: bool = false) -> bool:
    return _record(actual != expected, "ne", "not " + str(expected), actual, message, is_fatal)

func fatal_ne(actual, expected, message: String = "") -> bool:
    return ne(actual, expected, message, true)

func is_true(actual, message: String = "", is_fatal: bool = false) -> bool:
    return _record(bool(actual) == true, "true", true, actual, message, is_fatal)

func fatal_true(actual, message: String = "") -> bool:
    return is_true(actual, message, true)

func is_false(actual, message: String = "", is_fatal: bool = false) -> bool:
    return _record(bool(actual) == false, "false", false, actual, message, is_fatal)

func fatal_false(actual, message: String = "") -> bool:
    return is_false(actual, message, true)

func is_null(actual, message: String = "", is_fatal: bool = false) -> bool:
    return _record(actual == null, "null", null, actual, message, is_fatal)

func not_null(actual, message: String = "", is_fatal: bool = false) -> bool:
    return _record(actual != null, "not_null", "non-null", actual, message, is_fatal)

func fatal_not_null(actual, message: String = "") -> bool:
    return not_null(actual, message, true)

func approx(actual, expected, tolerance: float = 0.0001, message: String = "", is_fatal: bool = false) -> bool:
    var delta: float = abs(float(actual) - float(expected))
    return _record(delta <= tolerance, "approx", str(expected) + " +/- " + str(tolerance), actual, message, is_fatal)

func contains(container, item, message: String = "", is_fatal: bool = false) -> bool:
    var found: bool = false
    if container is String:
        found = container.contains(str(item))
    elif container is Array or container is PackedStringArray or container is Dictionary:
        found = item in container
    return _record(found, "contains", item, container, message, is_fatal)

func assert_has_signal(obj: Object, signal_name: StringName, message: String = "", is_fatal: bool = false) -> bool:
    var found: bool = obj != null and obj.has_signal(signal_name)
    return _record(found, "has_signal", signal_name, obj, message, is_fatal)

func assert_signal_emitted(obj: Object, signal_name: StringName, trigger: Callable, timeout_ms: int = 2000, message: String = "", signal_arity: int = 1) -> bool:
    if obj == null or not obj.has_signal(signal_name):
        return _record(false, "signal_emitted", signal_name, "missing signal", message)
    var emitted: Array[bool] = [false]
    var callback
    if signal_arity == 0:
        callback = func(): emitted[0] = true
    else:
        callback = func(_v): emitted[0] = true
    var err = obj.connect(signal_name, callback, CONNECT_ONE_SHOT)
    if err != OK:
        return _record(false, "signal_emitted", signal_name, "connect failed: " + str(err), message)
    trigger.call()
    var start: int = Time.get_ticks_msec()
    while not emitted[0] and Time.get_ticks_msec() - start < timeout_ms:
        OS.delay_msec(2)
    if obj.is_connected(signal_name, callback):
        obj.disconnect(signal_name, callback)
    return _record(emitted[0], "signal_emitted", signal_name, "not emitted", message)

func assert_no_signal(obj: Object, signal_name: StringName, trigger: Callable, wait_ms: int = 80, message: String = "", signal_arity: int = 1) -> bool:
    if obj == null or not obj.has_signal(signal_name):
        return _record(false, "no_signal", signal_name, "missing signal", message)
    var emitted: Array[bool] = [false]
    var callback
    if signal_arity == 0:
        callback = func(): emitted[0] = true
    else:
        callback = func(_v): emitted[0] = true
    var err = obj.connect(signal_name, callback, CONNECT_ONE_SHOT)
    if err != OK:
        return _record(false, "no_signal", signal_name, "connect failed: " + str(err), message)
    trigger.call()
    OS.delay_msec(wait_ms)
    if obj.is_connected(signal_name, callback):
        obj.disconnect(signal_name, callback)
    return _record(not emitted[0], "no_signal", signal_name, "unexpectedly emitted", message)

func assert_eventually(condition: Callable, timeout_ms: int = 2000, message: String = "") -> bool:
    var start: int = Time.get_ticks_msec()
    var ok: bool = false
    while Time.get_ticks_msec() - start < timeout_ms:
        ok = bool(condition.call())
        if ok:
            break
        OS.delay_msec(5)
    return _record(ok, "eventually", true, ok, message)

func assert_no_leaks(leaked: Array, message: String = "") -> bool:
    return _record(leaked.is_empty(), "node_leak", [], leaked, message)

func report_error(text: String) -> void:
    error_sink.append(text)

func assert_push_error(action: Callable, expected: String = "", message: String = "") -> bool:
    var before: int = error_sink.size()
    action.call()
    var captured: Array[String] = error_sink.slice(before)
    var matched: bool = false
    for item in captured:
        if expected.is_empty() or item.contains(expected):
            matched = true
            break
    return _record(matched, "push_error", expected, captured, message)

func assert_no_errors(action: Callable, message: String = "") -> bool:
    var before: int = error_sink.size()
    action.call()
    var captured: Array[String] = error_sink.slice(before)
    return _record(captured.is_empty(), "no_errors", [], captured, message)
