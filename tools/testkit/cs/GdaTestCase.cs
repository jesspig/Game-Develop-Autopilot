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
            foreach (var item in _leakWatch)
            {
                if (item != null && GodotObject.IsInstanceValid(item))
                {
                    leaked.Add(item.GetClass().ToString());
                    item.Free();
                }
            }
            _leakWatch.Clear();
            GdaAssert.RecordLeaks(leaked, "objects leaked by test");
        }

        public void Cleanup()
        {
            for (int i = _autofree.Count - 1; i >= 0; i--)
            {
                var item = _autofree[i];
                if (item != null && GodotObject.IsInstanceValid(item)) item.Free();
            }
            _autofree.Clear();
        }
    }
}
