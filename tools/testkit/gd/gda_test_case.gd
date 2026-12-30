class_name GdaTestCase
extends RefCounted

const GdaAssertScript = preload("res://addons/game-develop-autopilot/testkit/gda_assert.gd")

var assertions = GdaAssertScript.new()
var skipped_reason: String = ""
var _autofree: Array[Object] = []
var _leak_watch: Array[Object] = []

func before_all() -> void:
    pass

func before_each() -> void:
    pass

func after_each() -> void:
    pass

func after_all() -> void:
    pass

func skip(reason: String) -> void:
    skipped_reason = reason

func autofree(obj: Object) -> Object:
    if obj != null and not obj in _autofree:
        _autofree.append(obj)
    return obj

func instantiate_autofree(source) -> Object:
    var instance: Object = null
    if source is PackedScene:
        instance = source.instantiate()
    elif source is String:
        var loaded = load(source)
        if loaded is PackedScene:
            instance = loaded.instantiate()
        elif loaded is GDScript:
            instance = loaded.new()
    elif source is GDScript or (source is Object and source.get_class() == "CSharpScript"):
        instance = source.new()
    if instance != null:
        autofree(instance)
    return instance

func leak_watch(obj: Object) -> Object:
    if obj != null and not obj in _leak_watch:
        _leak_watch.append(obj)
    return obj

func assert_no_leaks() -> bool:
    var leaked: Array[String] = []
    for obj in _leak_watch:
        if is_instance_valid(obj):
            leaked.append(str(obj.get_class()))
            obj.free()
    _leak_watch.clear()
    return assertions.assert_no_leaks(leaked, "objects leaked by test")

func cleanup() -> void:
    for i in range(_autofree.size() - 1, -1, -1):
        var obj: Object = _autofree[i]
        if is_instance_valid(obj):
            obj.free()
    _autofree.clear()
