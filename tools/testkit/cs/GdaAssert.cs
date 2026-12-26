using System;
using System.Collections;
using System.Collections.Generic;
using System.Linq;
using Godot;

namespace Gda.TestKit
{
    public sealed class GdaAssertionFailure : Exception
    {
        public string Kind { get; }
        public string ExpectedText { get; }
        public string ActualText { get; }

        public GdaAssertionFailure(string kind, string expected, string actual, string message)
            : base(string.IsNullOrEmpty(message) ? kind + ": expected " + expected + ", got " + actual : message)
        {
            Kind = kind;
            ExpectedText = expected;
            ActualText = actual;
        }
    }

    public static class GdaAssert
    {
        [ThreadStatic]
        private static List<GdaAssertionFailure> _failures;
        [ThreadStatic]
        private static bool _fatal;
        [ThreadStatic]
        private static List<string> _errors;

        public static IReadOnlyList<GdaAssertionFailure> Failures => _failures ??= new List<GdaAssertionFailure>();
        public static bool Fatal => _fatal;
        public static IReadOnlyList<string> Errors => _errors ??= new List<string>();

        public static void Reset()
        {
            _failures = new List<GdaAssertionFailure>();
            _errors = new List<string>();
            _fatal = false;
        }

        public static bool RecordLeaks(IReadOnlyList<string> leaked, string message = "")
            => Record(leaked.Count == 0, "node_leak", "[]", leaked, message, false);

        public static void ReportError(string text)
        {
            (_errors ??= new List<string>()).Add(text);
        }

        private static bool Record(bool ok, string kind, object expected, object actual, string message, bool fatal)
        {
            if (ok) return true;
            (_failures ??= new List<GdaAssertionFailure>()).Add(
                new GdaAssertionFailure(kind, Format(expected), Format(actual), message));
            if (fatal) _fatal = true;
            return false;
        }

        private static string Format(object value)
        {
            if (value == null) return "null";
            if (value is IEnumerable items && !(value is string))
                return "[" + string.Join(",", items.Cast<object>().Select(Format)) + "]";
            return value.ToString();
        }

        public static bool Eq(object actual, object expected, string message = "", bool fatal = false)
            => Record(Equals(actual, expected), "eq", expected, actual, message, fatal);
        public static bool FatalEq(object actual, object expected, string message = "")
            => Eq(actual, expected, message, true);
        public static bool Ne(object actual, object expected, string message = "", bool fatal = false)
            => Record(!Equals(actual, expected), "ne", "not " + Format(expected), actual, message, fatal);
        public static bool FatalNe(object actual, object expected, string message = "")
            => Ne(actual, expected, message, true);
        public static bool True(object actual, string message = "", bool fatal = false)
            => Record(actual is bool b && b, "true", true, actual, message, fatal);
        public static bool FatalTrue(object actual, string message = "") => True(actual, message, true);
        public static bool False(object actual, string message = "", bool fatal = false)
            => Record(actual is bool b && !b, "false", false, actual, message, fatal);
        public static bool FatalFalse(object actual, string message = "") => False(actual, message, true);
        public static bool Null(object actual, string message = "", bool fatal = false)
            => Record(actual == null, "null", null, actual, message, fatal);
        public static bool NotNull(object actual, string message = "", bool fatal = false)
            => Record(actual != null, "not_null", "non-null", actual, message, fatal);
        public static bool FatalNotNull(object actual, string message = "") => NotNull(actual, message, true);
        public static bool Approx(double actual, double expected, double tolerance = 0.0001, string message = "", bool fatal = false)
            => Record(Math.Abs(actual - expected) <= tolerance, "approx", expected + "+/-" + tolerance, actual, message, fatal);

        public static bool Contains(object container, object item, string message = "", bool fatal = false)
        {
            bool found = false;
            if (container is string text && item != null) found = text.Contains(item.ToString());
            else if (container is IEnumerable items)
            {
                foreach (var current in items)
                    if (Equals(current, item)) { found = true; break; }
            }
            return Record(found, "contains", item, container, message, fatal);
        }

        public static bool HasSignal(GodotObject target, StringName signalName, string message = "", bool fatal = false)
            => Record(target != null && target.HasSignal(signalName), "has_signal", signalName, target, message, fatal);

        public static bool AssertSignalEmitted(GodotObject target, StringName signalName, Action trigger, int timeoutMs = 2000, string message = "", int signalArity = 1)
        {
            if (target == null || !target.HasSignal(signalName))
                return Record(false, "signal_emitted", signalName, "missing signal", message, false);
            bool emitted = false;
            var callable = signalArity == 0 ? Callable.From(() => emitted = true) : Callable.From<Variant>(_ => emitted = true);
            var connectError = target.Connect(signalName, callable);
            if (connectError != Error.Ok)
                return Record(false, "signal_emitted", signalName, "connect failed: " + connectError, message, false);
            try
            {
                trigger();
                var start = DateTime.UtcNow;
                while (!emitted && (DateTime.UtcNow - start).TotalMilliseconds < timeoutMs)
                    System.Threading.Thread.Sleep(2);
            }
            finally
            {
                if (target.IsConnected(signalName, callable))
                    target.Disconnect(signalName, callable);
            }
            return Record(emitted, "signal_emitted", signalName, "not emitted", message, false);
        }

        public static bool AssertNoSignal(GodotObject target, StringName signalName, Action trigger, int waitMs = 80, string message = "", int signalArity = 1)
        {
            if (target == null || !target.HasSignal(signalName))
                return Record(false, "no_signal", signalName, "missing signal", message, false);
            bool emitted = false;
            var callable = signalArity == 0 ? Callable.From(() => emitted = true) : Callable.From<Variant>(_ => emitted = true);
            var connectError = target.Connect(signalName, callable);
            if (connectError != Error.Ok)
                return Record(false, "no_signal", signalName, "connect failed: " + connectError, message, false);
            try
            {
                trigger();
                System.Threading.Thread.Sleep(waitMs);
            }
            finally
            {
                if (target.IsConnected(signalName, callable))
                    target.Disconnect(signalName, callable);
            }
            return Record(!emitted, "no_signal", signalName, "unexpectedly emitted", message, false);
        }

        public static bool AssertEventually(Func<bool> condition, int timeoutMs = 2000, string message = "")
        {
            bool ok = false;
            var start = DateTime.UtcNow;
            while ((DateTime.UtcNow - start).TotalMilliseconds < timeoutMs)
            {
                ok = condition();
                if (ok) break;
                System.Threading.Thread.Sleep(5);
            }
            return Record(ok, "eventually", true, ok, message, false);
        }

        public static bool AssertPushError(Action action, string expected = "", string message = "")
        {
            int before = Errors.Count;
            action();
            var captured = Errors.Skip(before).ToList();
            bool matched = captured.Any(item => string.IsNullOrEmpty(expected) || item.Contains(expected));
            return Record(matched, "push_error", expected, captured, message, false);
        }

        public static bool AssertNoErrors(Action action, string message = "")
        {
            int before = Errors.Count;
            action();
            var captured = Errors.Skip(before).ToList();
            return Record(captured.Count == 0, "no_errors", "[]", captured, message, false);
        }
    }
}
