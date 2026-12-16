using System;
using Godot;
using Godot.Collections;

public partial class BridgeProbe : Node
{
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
