using System;
using System.Collections.Generic;
using Godot;

namespace Gda.TestKit
{
    public sealed class GdScriptCallException : Exception
    {
        public string ReasonCode { get; }
        public string TargetPath { get; }
        public string Member { get; }

        public GdScriptCallException(string reasonCode, string targetPath, string member, string detail)
            : base(reasonCode + ": " + targetPath + "." + member + " (" + detail + ")")
        {
            ReasonCode = reasonCode;
            TargetPath = targetPath;
            Member = member;
        }
    }

    public sealed class GdScriptRef
    {
        private readonly GodotObject _target;

        public GdScriptRef(GodotObject target)
        {
            _target = target ?? throw new GdScriptCallException("missing_target", "", "", "target is null");
        }

        public GodotObject Target => _target;
        private string Path => _target is Node node ? (node.IsInsideTree() ? node.GetPath().ToString() : node.Name.ToString()) : _target.GetType().Name;

        public Variant Get(string property)
        {
            if (!_target.HasMethod("get"))
                throw new GdScriptCallException("missing_property", Path, property, "target has no get method");
            return _target.Get(property);
        }

        public void Set(string property, Variant value)
        {
            if (!_target.HasMethod("set"))
                throw new GdScriptCallException("missing_property", Path, property, "target has no set method");
            var before = _target.Get(property);
            _target.Set(property, value);
            var after = _target.Get(property);
            if (!Equivalent(after, value))
            {
                string detail = before.Equals(after) ? "write was ignored" : "readback differs from assigned value";
                throw new GdScriptCallException("property_mismatch", Path, property, detail);
            }
        }

        private static bool Equivalent(Variant actual, Variant expected)
        {
            if (actual.Equals(expected)) return true;
            bool actualNumeric = actual.VariantType == Variant.Type.Int || actual.VariantType == Variant.Type.Float;
            bool expectedNumeric = expected.VariantType == Variant.Type.Int || expected.VariantType == Variant.Type.Float;
            if (actualNumeric && expectedNumeric)
            {
                double left = actual.VariantType == Variant.Type.Int ? actual.AsInt64() : actual.AsDouble();
                double right = expected.VariantType == Variant.Type.Int ? expected.AsInt64() : expected.AsDouble();
                return Math.Abs(left - right) <= 0.0001 * Math.Max(1.0, Math.Max(Math.Abs(left), Math.Abs(right)));
            }
            bool actualString = actual.VariantType == Variant.Type.String || actual.VariantType == Variant.Type.StringName || actual.VariantType == Variant.Type.NodePath;
            bool expectedString = expected.VariantType == Variant.Type.String || expected.VariantType == Variant.Type.StringName || expected.VariantType == Variant.Type.NodePath;
            if (actualString && expectedString) return actual.ToString() == expected.ToString();
            if (actual.VariantType == Variant.Type.Array && expected.VariantType == Variant.Type.Array)
            {
                var left = actual.AsGodotArray();
                var right = expected.AsGodotArray();
                if (left.Count != right.Count) return false;
                for (int i = 0; i < left.Count; i++)
                    if (!Equivalent(left[i], right[i])) return false;
                return true;
            }
            if (actual.VariantType == Variant.Type.Dictionary && expected.VariantType == Variant.Type.Dictionary)
            {
                var left = actual.AsGodotDictionary();
                var right = expected.AsGodotDictionary();
                if (left.Count != right.Count) return false;
                foreach (var key in right.Keys)
                {
                    Variant found = default;
                    bool matched = false;
                    foreach (var candidate in left.Keys)
                    {
                        if (Equivalent(candidate, key)) { found = candidate; matched = true; break; }
                    }
                    if (!matched || !Equivalent(left[found], right[key])) return false;
                }
                return true;
            }
            return false;
        }

        public Variant Call(string method, params Variant[] args)
        {
            if (!_target.HasMethod(method))
                throw new GdScriptCallException("missing_method", Path, method, "method not found on target");
            return _target.Call(method, args);
        }

        public void Connect(StringName signal, Callable handler)
        {
            if (!_target.HasSignal(signal))
                throw new GdScriptCallException("missing_signal", Path, signal.ToString(), "signal not found on target");
            var error = _target.Connect(signal, handler);
            if (error != Error.Ok)
                throw new GdScriptCallException("connect_failed", Path, signal.ToString(), error.ToString());
        }

        public Godot.Collections.Dictionary ToStructuredError(Exception error)
        {
            if (error is GdScriptCallException typed)
                return new Godot.Collections.Dictionary
                {
                    { "reason_code", typed.ReasonCode },
                    { "target", typed.TargetPath },
                    { "member", typed.Member },
                    { "message", typed.Message }
                };
            return new Godot.Collections.Dictionary
            {
                { "reason_code", "invocation_failed" },
                { "message", error.Message }
            };
        }
    }
}
