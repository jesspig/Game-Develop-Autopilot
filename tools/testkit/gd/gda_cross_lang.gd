class_name GdaCrossLang
extends RefCounted

static func csharp_available() -> bool:
    return ClassDB.class_exists("CSharpScript")

static func load_csharp_script(path: String):
    if not csharp_available():
        return null
    if not ResourceLoader.exists(path):
        return null
    return load(path)

static func instantiate_csharp(script_path: String, scene_path: String = ""):
    if not csharp_available():
        return {"ok": false, "status": "skipped", "reason": "C# runtime unavailable (standard Godot build)"}
    if not scene_path.is_empty() and ResourceLoader.exists(scene_path):
        var packed = load(scene_path)
        if packed is PackedScene:
            return {"ok": true, "status": "ok", "instance": packed.instantiate()}
    if not ResourceLoader.exists(script_path):
        return {"ok": false, "status": "failed", "reason": "C# script not found: " + script_path}
    var cs_script = load(script_path)
    if cs_script == null:
        return {"ok": false, "status": "failed", "reason": "C# script failed to load: " + script_path + " (check class name matches filename and assembly name matches project name)"}
    var type_name: String = script_path.get_file().get_basename()
    if not ProjectSettings.get_global_class_list().any(func(item): return str(item.get("class", "")) == type_name):
        return {"ok": false, "status": "failed", "reason": "C# global class not registered: " + type_name + " (add [GlobalClass], match filename, compile assembly)"}
    var auto_scene_path: String = script_path.get_basename() + ".tscn"
    if ResourceLoader.exists(auto_scene_path):
        var scene = load(auto_scene_path)
        if scene is PackedScene:
            return {"ok": true, "status": "ok", "instance": scene.instantiate()}
    return {"ok": false, "status": "failed", "reason": "C# node requires a matching .tscn scene or [GlobalClass] constructor: " + type_name}
