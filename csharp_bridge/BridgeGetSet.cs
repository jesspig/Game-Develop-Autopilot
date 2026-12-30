using System;
using System.Reflection;
using Godot;
using Godot.Collections;

public partial class GdaCSharpBridge : RefCounted
{

    public Godot.Collections.Dictionary get_prop(Variant obj, StringName name, Variant allowNonPublic)
    {
        beginRequest();
        return withConversionError(GetProperty(obj, name, allowNonPublic));
    }

    private Godot.Collections.Dictionary GetProperty(Variant obj, StringName name, Variant allowNonPublic)
    {
        try
        {
            GodotObject target = RequireObject(obj);
            string key = name.ToString();
            Godot.Collections.Dictionary engineInfo;
            if (TryGetEngineProperty(target, key, out engineInfo))
            {
                return OkWithValue(WrapResult(target.Get(name), 0, ref _lastConversionError));
            }
            Type t = target.GetType();
            bool allow_non_public = ReadAllowNonPublic(allowNonPublic);
            BindingFlags flags = ResolveFlags(allow_non_public);
            PropertyInfo prop = FindProperty(t, key, flags);
            if (prop != null)
            {
                if (prop.GetIndexParameters().Length > 0)
                {
                    return Fail("property '" + key + "' on " + t.FullName + " is an indexer, which is not supported");
                }
                MethodInfo getter = prop.GetGetMethod(allow_non_public);
                if (getter == null)
                {
                    return Fail("property '" + key + "' on " + t.FullName + " has no getter");
                }
                return OkWithValue(WrapResult(prop.GetValue(getter.IsStatic ? null : (object)target), 0, ref _lastConversionError));
            }
            FieldInfo field = FindField(t, key, flags);
            if (field != null)
            {
                return OkWithValue(WrapResult(field.GetValue(field.IsStatic ? null : (object)target), 0, ref _lastConversionError));
            }
            return Fail("property '" + key + "' not found on " + t.FullName);
        }
        catch (Exception e)
        {
            return Fail(UnwrapMessage(e));
        }
    }

    public Godot.Collections.Dictionary set_prop(Variant obj, StringName name, Variant value, Variant allowNonPublic)
    {
        beginRequest();
        return withConversionError(SetProperty(obj, name, value, allowNonPublic));
    }

    private Godot.Collections.Dictionary SetProperty(Variant obj, StringName name, Variant value, Variant allowNonPublic)
    {
        try
        {
            GodotObject target = RequireObject(obj);
            string key = name.ToString();
            Godot.Collections.Dictionary engineInfo;
            if (TryGetEngineProperty(target, key, out engineInfo))
            {
                if (!EnginePropertyAccepts(engineInfo, value))
                {
                    return Fail("cannot assign " + value.VariantType + " to engine property '" + key + "'");
                }
                Variant before = target.Get(name);
                target.Set(name, value);
                Variant after = target.Get(name);
                if ((before.VariantType == value.VariantType && before.Equals(value)) && !after.Equals(value))
                {
                    return Fail("engine property '" + key + "' rejected the assigned value");
                }
                return Ok();
            }
            Type t = target.GetType();
            bool allow_non_public = ReadAllowNonPublic(allowNonPublic);
            BindingFlags flags = ResolveFlags(allow_non_public);
            PropertyInfo prop = FindProperty(t, key, flags);
            if (prop != null)
            {
                if (prop.GetIndexParameters().Length > 0)
                {
                    return Fail("property '" + key + "' on " + t.FullName + " is an indexer, which is not supported");
                }
                MethodInfo setter = prop.GetSetMethod(allow_non_public);
                if (setter == null)
                {
                    return Fail("property '" + key + "' on " + t.FullName + " is read-only");
                }
                object converted;
                if (!TryConvertArg(value, prop.PropertyType, out converted))
                {
                    return Fail("cannot convert value to " + prop.PropertyType.FullName + " for property '" + key + "'");
                }
                try
                {
                    prop.SetValue(setter.IsStatic ? null : (object)target, converted);
                }
                catch (TargetInvocationException tie)
                {
                    return Fail(UnwrapMessage(tie));
                }
                return Ok();
            }
            FieldInfo field = FindField(t, key, flags);
            if (field != null)
            {
                if (field.IsInitOnly)
                {
                    return Fail("field '" + key + "' on " + t.FullName + " is read-only");
                }
                object converted;
                if (!TryConvertArg(value, field.FieldType, out converted))
                {
                    return Fail("cannot convert value to " + field.FieldType.FullName + " for field '" + key + "'");
                }
                try
                {
                    field.SetValue(field.IsStatic ? null : (object)target, converted);
                }
                catch (TargetInvocationException tie)
                {
                    return Fail(UnwrapMessage(tie));
                }
                return Ok();
            }
            return Fail("property '" + key + "' not found on " + t.FullName);
        }
        catch (Exception e)
        {
            return Fail(UnwrapMessage(e));
        }
    }

    private static bool TryGetEngineProperty(GodotObject target, string key, out Godot.Collections.Dictionary found)
    {
        Godot.Collections.Array<Godot.Collections.Dictionary> props = target.GetPropertyList();
        for (int i = 0; i < props.Count; i++)
        {
            Godot.Collections.Dictionary info = props[i];
            Variant raw;
            if (info.TryGetValue("name", out raw) && raw.ToString() == key)
            {
                found = info;
                return true;
            }
        }
        found = null;
        return false;
    }

    private static string UnwrapMessage(Exception error)
    {
        TargetInvocationException tie = error as TargetInvocationException;
        return tie != null && tie.InnerException != null ? tie.InnerException.Message : error.Message;
    }

    private static PropertyInfo FindProperty(Type t, string key, BindingFlags flags)
    {
        for (Type current = t; current != null; current = current.BaseType)
        {
            PropertyInfo found = current.GetProperty(key, flags | BindingFlags.DeclaredOnly);
            if (found != null)
            {
                return found;
            }
        }
        return null;
    }

    private static FieldInfo FindField(Type t, string key, BindingFlags flags)
    {
        for (Type current = t; current != null; current = current.BaseType)
        {
            FieldInfo found = current.GetField(key, flags | BindingFlags.DeclaredOnly);
            if (found != null)
            {
                return found;
            }
        }
        return null;
    }

    private static bool EnginePropertyAccepts(Godot.Collections.Dictionary info, Variant value)
    {
        Variant raw;
        if (info == null || !info.TryGetValue("type", out raw) || raw.VariantType != Variant.Type.Int)
        {
            return true;
        }
        int expected = raw.AsInt32();
        int actual = (int)value.VariantType;
        if (expected == actual)
        {
            return true;
        }
        if (expected == (int)Variant.Type.Int && actual == (int)Variant.Type.Float)
        {
            return true;
        }
        if (expected == (int)Variant.Type.Float && actual == (int)Variant.Type.Int)
        {
            return true;
        }
        if ((expected == (int)Variant.Type.String || expected == (int)Variant.Type.StringName || expected == (int)Variant.Type.NodePath)
            && (actual == (int)Variant.Type.String || actual == (int)Variant.Type.StringName || actual == (int)Variant.Type.NodePath))
        {
            return true;
        }
        return false;
    }

    private static bool ReadAllowNonPublic(Variant options)
    {
        if (options.VariantType == Variant.Type.Bool)
        {
            return options.AsBool();
        }
        if (options.VariantType == Variant.Type.Array)
        {
            Godot.Collections.Array items = options.AsGodotArray();
            if (items.Count > 3 && items[3].VariantType == Variant.Type.Bool)
            {
                return items[3].AsBool();
            }
            return false;
        }
        if (options.VariantType == Variant.Type.Dictionary)
        {
            Godot.Collections.Dictionary table = options.AsGodotDictionary();
            Variant raw;
            if (table.TryGetValue("allow_non_public", out raw) && raw.VariantType == Variant.Type.Bool)
            {
                return raw.AsBool();
            }
            return false;
        }
        return false;
    }

    private BindingFlags ResolveFlags(bool allowNonPublic)
    {
        if (allowNonPublic)
        {
            return MemberFlags;
        }
        return BindingFlags.Public | BindingFlags.Instance | BindingFlags.Static;
    }
}
