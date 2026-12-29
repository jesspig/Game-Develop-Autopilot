using System;
using System.Collections.Generic;
using Godot;

namespace Gda.TestKit
{
    public partial class GdaTestCase : Node
    {
        private readonly List<GodotObject> _autofree = new List<GodotObject>();
        private readonly List<GodotObject> _leakWatch = new List<GodotObject>();
        public string SkippedReason { get; private set; } = "";

        public virtual void BeforeAll() { }
        public virtual void BeforeEach() { }
        public virtual void AfterEach() { }
        public virtual void AfterAll() { }

        public void Skip(string reason) => SkippedReason = reason ?? "";

        public T AutoFree<T>(T value) where T : GodotObject
        {
            if (value != null && !_autofree.Contains(value)) _autofree.Add(value);
            return value;
        }

        public GodotObject InstantiateAutofree(string resourcePath)
        {
            var resource = GD.Load(resourcePath);
            GodotObject instance = null;
            if (resource is PackedScene packed) instance = packed.Instantiate();
            else if (resource is GDScript gdScript) instance = gdScript.New().AsGodotObject();
            else if (resource is CSharpScript csharpScript) instance = csharpScript.New().AsGodotObject();
            if (instance != null) AutoFree(instance);
            return instance;
        }

        public T LeakWatch<T>(T value) where T : GodotObject
        {
            if (value != null && !_leakWatch.Contains(value)) _leakWatch.Add(value);
            return value;
        }

        public void AssertNoLeaks()
        {
            var leaked = new List<string>();
            var snapshot = _leakWatch.ToArray();
            _leakWatch.Clear();
            foreach (var item in snapshot)
            {
                if (item != null && GodotObject.IsInstanceValid(item))
                {
                    leaked.Add(item.GetClass().ToString());
                    try { item.Free(); }
                    catch (Exception e) { GdaAssert.ReportError("leak free failed: " + e.Message); }
                }
            }
            GdaAssert.RecordLeaks(leaked, "objects leaked by test");
        }

        public void Cleanup()
        {
            var snapshot = _autofree.ToArray();
            _autofree.Clear();
            for (int i = snapshot.Length - 1; i >= 0; i--)
            {
                var item = snapshot[i];
                if (item != null && GodotObject.IsInstanceValid(item))
                {
                    try { item.Free(); }
                    catch (Exception e) { GdaAssert.ReportError("autofree failed: " + e.Message); }
                }
            }
        }
    }
}
