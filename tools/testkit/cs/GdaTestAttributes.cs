using System;

namespace Gda.TestKit
{
    [AttributeUsage(AttributeTargets.Class)]
    public sealed class GdaSuiteAttribute : Attribute
    {
        public string Name { get; set; }
        public string[] Tags { get; set; }
        public string Layer { get; set; }

        public GdaSuiteAttribute(string name = "", string layer = "unit", params string[] tags)
        {
            Name = name;
            Layer = layer;
            Tags = tags ?? Array.Empty<string>();
        }
    }

    [AttributeUsage(AttributeTargets.Method)]
    public sealed class GdaTestAttribute : Attribute
    {
        public string[] Tags { get; set; }
        public string Layer { get; set; }
        public int TimeoutMs { get; set; }
        public string Target { get; set; } = "";

        public GdaTestAttribute(string layer = "", int timeout_ms = 0, params string[] tags)
        {
            Layer = layer;
            TimeoutMs = timeout_ms;
            Tags = tags ?? Array.Empty<string>();
        }
    }

    [AttributeUsage(AttributeTargets.Method)]
    public sealed class BeforeAllAttribute : Attribute { }

    [AttributeUsage(AttributeTargets.Method)]
    public sealed class BeforeEachAttribute : Attribute { }

    [AttributeUsage(AttributeTargets.Method)]
    public sealed class AfterEachAttribute : Attribute { }

    [AttributeUsage(AttributeTargets.Method)]
    public sealed class AfterAllAttribute : Attribute { }
}
