using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using Godot;
using Godot.Collections;

[Flags]
public enum ProbeBigFlags : ulong
{
    High = 1UL << 63,
}

public partial class ProbeShadowBase : GodotObject
{
    public int Shadowed { get; set; }
}

public partial class ProbeShadowDerived : ProbeShadowBase
{
    public new string Shadowed { get; set; }
}

public partial class ProbeLeakNode : Node
{
    public Action OnExit;
    public override void _Notification(int what) { if (what == 1) OnExit?.Invoke(); }
}

public partial class ProbeSkipCase : Gda.TestKit.GdaTestCase
{
    public static bool AfterAllFromSkip;
    [Gda.TestKit.AfterAll]
    public void HookAfterAll() { if (!string.IsNullOrEmpty(SkippedReason)) AfterAllFromSkip = true; }
    public void RunSkip() => Skip("probe skip");
    public void RunControlChars() => Gda.TestKit.GdaAssert.True(false, "tab\there\bback\f\0nul");
}

public partial class BridgeProbe : Node
{
    public float FloatField { get; set; }
    public Godot.Collections.Array Items { get; set; } = new Godot.Collections.Array();
    public int Overload(object a, int b) => 1;
    public int Overload(int a, object b) => 2;
    public int PointList(System.Collections.Generic.List<Vector2I> values) => values.Count;
    public System.Collections.Generic.List<Vector2I> BuildPoints() => new System.Collections.Generic.List<Vector2I> { new Vector2I(1, 2), new Vector2I(3, 4) };
    public int SetCount(ISet<int> values) => values.Count;
    public int MapCount(System.Collections.Generic.Dictionary<string, string> map) => map.Count;
    public string DecimalString(decimal v) => v.ToString(System.Globalization.CultureInfo.InvariantCulture);
    public ProbeBigFlags BigFlag() => ProbeBigFlags.High;
    public ulong BigUlong() => ulong.MaxValue;
    public event Action<object> UnsupportedEvent;
    public void CollectInt(int value) { }
    public ProbeShadowDerived ShadowTarget { get; } = new ProbeShadowDerived();
    public int BadGetter => throw new InvalidOperationException("inner getter failure");
    public int BadSetter { set => throw new InvalidOperationException("inner setter failure"); }
    public int Sequence(int[] values) => values.Length;
    public int Vectors(Vector3I[] values) => values.Length;
    public int Choose(int[] values) => values.Length;
    public int Choose(string value) => value.Length;
    public object Unknown() => new object();
    public object Empty() => null;
    public int Good() => 42;
    public object UnknownValue => new object();
    public Vector2I[] Points { get; set; }
    public int CountValue { get; set; }
    public int Throwing() => throw new Exception("probe exception");

    public override void _Ready()
    {
        using var bridge = new GdaCSharpBridge();
        int failures = 0;
        void Check(bool ok, string name)
        {
            GD.Print(name, ok ? " PASS" : " FAIL");
            if (!ok) failures++;
        }
        Dictionary Call(string method, params Variant[] args)
        {
            var reply = bridge.call_method(this, method, new Godot.Collections.Array(args));
            GD.Print(method, " ", reply);
            return reply;
        }
        void Next(string after)
        {
            Check(bridge.consumeConversionError() == "", after + " consumed");
            var next = Call(nameof(Good));
            Check(next["ok"].AsBool() && next["value"].AsInt32() == 42 && !next.ContainsKey("conversion_error"), after + " clean");
        }
        try
        {
            var sequence = Call(nameof(Sequence), "invalid");
            Check(!sequence["ok"].AsBool() && sequence["conversion_error"].AsString().Contains("unsupported packed array"), "sequence");
            Next("sequence");
            var vector = Call(nameof(Vectors), Variant.From(new int[] { 1, 2 }));
            Check(!vector["ok"].AsBool() && vector["conversion_error"].AsString().Contains("multiple of 3"), "vector");
            Next("vector");
            var unknown = Call(nameof(Unknown));
            Check(unknown["ok"].AsBool() && unknown["conversion_error"].AsString().Contains("System.Object"), "unknown");
            Next("unknown");
            var empty = Call(nameof(Empty));
            Check(empty["value"].VariantType == Variant.Type.Nil && !empty.ContainsKey("conversion_error"), "null");
            var thrown = Call(nameof(Throwing));
            Check(!thrown["ok"].AsBool() && thrown["error"].AsString().Contains("probe exception"), "exception");
            Next("exception");
            var read = bridge.get_prop(this, nameof(UnknownValue), false);
            Check(read["ok"].AsBool() && read.ContainsKey("conversion_error"), "unknown property");
            var cleanRead = bridge.get_prop(this, nameof(CountValue), false);
            Check(cleanRead["ok"].AsBool() && !cleanRead.ContainsKey("conversion_error") && bridge.lastConversionError()["ok"].AsBool(), "clean read");
            var write = bridge.set_prop(this, nameof(Points), Variant.From(new int[] { 1 }), false);
            Check(!write["ok"].AsBool() && write.ContainsKey("conversion_error"), "invalid property");
            var cleanWrite = bridge.set_prop(this, nameof(CountValue), 5, false);
            Check(cleanWrite["ok"].AsBool() && CountValue == 5 && !cleanWrite.ContainsKey("conversion_error") && bridge.lastConversionError()["ok"].AsBool(), "clean write");
            Next("properties");
            var chosen = Call(nameof(Choose), "correct");
            Check(chosen["value"].AsInt32() == 7 && !chosen.ContainsKey("conversion_error"), "winning overload");
            var dominance = Call(nameof(Overload), 1, 2);
            Check(dominance["ok"].AsBool() && dominance["value"].AsInt32() == 2 && !dominance.ContainsKey("conversion_error"), "overload dominance");
            var list = Call(nameof(PointList), Variant.From(new int[] { 1, 2, 3, 4 }));
            Check(list["ok"].AsBool() && list["value"].AsInt32() == 2 && !list.ContainsKey("conversion_error"), "flat vector to list");
            var built = Call(nameof(BuildPoints));
            Check(built["ok"].AsBool() && !built.ContainsKey("conversion_error"), "build vector list");
            var roundtrip = Call(nameof(PointList), built["value"]);
            Check(roundtrip["ok"].AsBool() && roundtrip["value"].AsInt32() == 2 && !roundtrip.ContainsKey("conversion_error"), "vector list roundtrip");
            var setCount = Call(nameof(SetCount), Variant.From(new int[] { 1, 2 }));
            Check(!setCount["ok"].AsBool() && setCount["error"].AsString().Contains("no overload"), "unsupported sequence interface");
            var nilKey = new Godot.Collections.Dictionary { { default(Variant), "x" } };
            var mapCount = Call(nameof(MapCount), nilKey);
            Check(!mapCount["ok"].AsBool() && mapCount["error"].AsString().Contains("no overload"), "nil dictionary key");
            var decimalValue = Call(nameof(DecimalString), long.MaxValue);
            Check(decimalValue["ok"].AsBool() && decimalValue["value"].AsString() == "9223372036854775807" && !decimalValue.ContainsKey("conversion_error"), "decimal precision");
            var flagValue = Call(nameof(BigFlag));
            Check(flagValue["ok"].AsBool() && flagValue["value"].AsInt64() == long.MinValue && !flagValue.ContainsKey("conversion_error"), "ulong enum");
            var ulongValue = Call(nameof(BigUlong));
            Check(ulongValue["ok"].AsBool() && ulongValue["value"].AsInt64() == -1L && !ulongValue.ContainsKey("conversion_error"), "ulong return");
            var shadowObj = bridge.get_prop(this, nameof(ShadowTarget), false);
            Check(shadowObj["ok"].AsBool(), "shadow object");
            var shadowRead = bridge.get_prop(shadowObj["value"], "Shadowed", false);
            Check(shadowRead["ok"].AsBool(), "shadowed property read");
            var shadowWrite = bridge.set_prop(shadowObj["value"], "Shadowed", "17", false);
            Check(shadowWrite["ok"].AsBool(), "shadowed property write");
            var badRead = bridge.get_prop(this, nameof(BadGetter), false);
            Check(!badRead["ok"].AsBool() && badRead["error"].AsString().Contains("inner getter failure"), "getter exception");
            var badWrite = bridge.set_prop(this, nameof(BadSetter), 3, false);
            Check(!badWrite["ok"].AsBool() && badWrite["error"].AsString().Contains("inner setter failure"), "setter exception");
            var badEngineWrite = bridge.set_prop(this, "process_mode", "not_a_mode", false);
            Check(!badEngineWrite["ok"].AsBool(), "engine property reject");
            var sub = bridge.subscribe(this, nameof(UnsupportedEvent), this, nameof(CollectInt));
            Check(sub["ok"].AsBool(), "subscribe event");
            UnsupportedEvent?.Invoke(new object());
            var health = bridge.subscriptionHealth(sub["token"].AsUInt64());
            Check(health["failures"].AsInt64() > 0 && health["last_error"].AsString().Length > 0, "event conversion error health");
            bridge.unsubscribe(sub["token"].AsUInt64());
            bridge.unsubscribe(sub["token"].AsUInt64());
            var refProbe = new Gda.TestKit.GdScriptRef(this);
            bool normalizedOk = true;
            bool ignoredCaught = false;
            try { refProbe.Set("FloatField", 0.1d); } catch (Exception) { normalizedOk = false; }
            try
            {
                var ignored = new Node();
                new Gda.TestKit.GdScriptRef(ignored).Set("process_mode", "not_a_mode");
            }
            catch (Gda.TestKit.GdScriptCallException e) { ignoredCaught = e.ReasonCode == "property_mismatch"; }
            bool arrayOk = true;
            try { refProbe.Set("Items", new Godot.Collections.Array { 1, 2 }); } catch (Exception) { arrayOk = false; }
            Check(normalizedOk && ignoredCaught && arrayOk, "testkit tolerant readback");
            var skipCase = new ProbeSkipCase();
            ProbeSkipCase.AfterAllFromSkip = false;
            string caseFile = Path.Combine(Path.GetTempPath(), "gda_probe_cases.txt");
            string resultFile = Path.Combine(Path.GetTempPath(), "gda_probe_results.txt");
            File.WriteAllLines(caseFile, new[] { "ProbeSkipCase|RunSkip|skip_probe", "ProbeSkipCase|RunControlChars|ctrl_probe" });
            new Gda.TestKit.GdaCSharpRunner().RunCases(caseFile, resultFile);
            var resultLines = File.ReadAllLines(resultFile);
            Check(ProbeSkipCase.AfterAllFromSkip, "skip runs AfterAll hooks");
            Check(resultLines.Length == 2 && resultLines.All(line =>
            {
                try { System.Text.Json.JsonDocument.Parse(line); return true; } catch { return false; }
            }) && resultLines[1].Contains("\\u0009"), "runner escapes control chars");
            var script = GD.Load("res://BridgeProbe.cs");
            var testCase = new Gda.TestKit.GdaTestCase();
            var instantiated = testCase.InstantiateAutofree("res://BridgeProbe.cs");
            Check(script is CSharpScript && instantiated != null, "testkit instantiates CSharpScript");
            instantiated?.Free();
            testCase.Cleanup();
            var leakCase = new ProbeSkipCase();
            var leakNode = new ProbeLeakNode();
            leakNode.OnExit = () => leakCase.LeakWatch(new Node());
            leakCase.LeakWatch(leakNode);
            Gda.TestKit.GdaAssert.Reset();
            bool leaksOk = true;
            try { leakCase.AssertNoLeaks(); } catch (Exception) { leaksOk = false; }
            Check(leaksOk && Gda.TestKit.GdaAssert.Errors.Count == 0, "teardown collection mutation");
        }
        catch (Exception error)
        {
            GD.Print(error);
            failures++;
        }
        GD.Print("Bridge probe failures=", failures);
        GetTree().Quit(failures == 0 ? 0 : 1);
    }
}
