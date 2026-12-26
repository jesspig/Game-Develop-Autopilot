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
            _target.Set(property, value);
            if (!_target.Get(property).Equals(value))
                throw new GdScriptCallException("property_mismatch", Path, property, "readback differs from assigned value");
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
