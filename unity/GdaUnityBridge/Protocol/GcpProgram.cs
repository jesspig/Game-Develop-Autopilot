using System;
using System.Collections.Generic;
using System.Text.RegularExpressions;

namespace Gda.UnityBridge.Protocol
{
    public sealed class ProgramStep
    {
        public string Action;
        public string Dimension;
        public string Target;
        public JsonNode Args;
        public bool Confirm;
        public string As;
        public List<string> Flags = new List<string>();
        public string Backend;
    }

    public sealed class ProgramSpec
    {
        public string Backend;
        public List<ProgramStep> Steps = new List<ProgramStep>();
        public List<KeyValuePair<string, string>> Memory = new List<KeyValuePair<string, string>>();
    }

    public static class GcpProgram
    {
        public const int MaxSteps = 1024;
        public const int MaxDepth = 64;
        public const int MaxReferenceChain = 64;
        public static readonly int MaxSerializedBytes = GcpConstants.MaxAuthenticatedFrame;

        private static readonly HashSet<string> StepKeys = new HashSet<string>(StringComparer.Ordinal)
        {
            "action", "dimension", "target", "args", "confirm", "as", "flags", "backend"
        };
        private static readonly HashSet<string> RootKeys = new HashSet<string>(StringComparer.Ordinal)
        {
            "v", "backend", "steps", "memory"
        };
        private static readonly Regex AliasPattern = new Regex("^[A-Za-z0-9_-]+$", RegexOptions.CultureInvariant);

        public static int Parse(string programText, out ProgramSpec result, out string error)
        {
            result = null;
            error = "";
            if (programText == null || System.Text.Encoding.UTF8.GetByteCount(programText) > MaxSerializedBytes)
            {
                error = "program exceeds 4 MiB";
                return GcpError.InvalidArguments;
            }
            JsonNode root;
            string parseError;
            if (!JsonNode.TryParse(programText, out root, out parseError))
            {
                error = "invalid program JSON: " + parseError;
                return GcpError.InvalidArguments;
            }
            if (root.Kind != JsonKind.Object) { error = "program root must be an object"; return GcpError.InvalidArguments; }
            foreach (var pair in root.Members)
                if (!RootKeys.Contains(pair.Key)) { error = "disallowed program field: " + pair.Key; return GcpError.InvalidArguments; }
            JsonNode v = root.Get("v");
            if (v == null || v.Kind != JsonKind.Integer || v.AsInteger != 1) { error = "unsupported program version"; return GcpError.UnsupportedVersion; }
            JsonNode backend = root.Get("backend");
            if (backend == null || backend.Kind != JsonKind.String || backend.AsString.Length == 0)
            {
                error = "program backend is required";
                return GcpError.InvalidArguments;
            }
            JsonNode steps = root.Get("steps");
            if (steps == null || steps.Kind != JsonKind.Array || steps.Items.Count < 1 || steps.Items.Count > MaxSteps)
            {
                error = "program steps must contain 1..1024 items";
                return GcpError.InvalidArguments;
            }
            result = new ProgramSpec { Backend = backend.AsString };
            var aliases = new HashSet<string>(StringComparer.Ordinal);
            JsonNode memory = root.Get("memory");
            if (memory != null)
            {
                if (memory.Kind != JsonKind.Array) { error = "memory must be an array"; return GcpError.InvalidArguments; }
                foreach (JsonNode entry in memory.Items)
                {
                    if (entry.Kind != JsonKind.Object || entry.Count != 2)
                    {
                        error = "invalid memory entry";
                        return GcpError.InvalidArguments;
                    }
                    JsonNode asNode = entry.Get("as");
                    JsonNode fromNode = entry.Get("from");
                    if (asNode == null || asNode.Kind != JsonKind.String || !IsAlias(asNode.AsString) ||
                        fromNode == null || fromNode.Kind != JsonKind.String || !IsAlias(fromNode.AsString) ||
                        !aliases.Add(asNode.AsString))
                    {
                        error = "invalid memory alias mapping";
                        return GcpError.InvalidArguments;
                    }
                    result.Memory.Add(new KeyValuePair<string, string>(asNode.AsString, fromNode.AsString));
                }
            }
            foreach (JsonNode stepNode in steps.Items)
            {
                int code = ParseStep(stepNode, result.Backend, aliases, out ProgramStep step, out error);
                if (code != 0) return code;
                result.Steps.Add(step);
            }
            return GcpError.None;
        }

        private static int ParseStep(JsonNode node, string rootBackend, HashSet<string> aliases,
                                     out ProgramStep step, out string error)
        {
            step = null;
            error = "";
            if (node.Kind != JsonKind.Object) { error = "step must be an object"; return GcpError.InvalidArguments; }
            foreach (var pair in node.Members)
                if (!StepKeys.Contains(pair.Key)) { error = "disallowed step field: " + pair.Key; return GcpError.InvalidArguments; }
            JsonNode action = node.Get("action");
            if (action == null || action.Kind != JsonKind.String || action.AsString.Length < 1 || action.AsString.Length > 64)
            {
                error = "invalid step action";
                return GcpError.InvalidArguments;
            }
            step = new ProgramStep { Action = action.AsString };
            JsonNode dimension = node.Get("dimension");
            if (dimension != null)
            {
                if (dimension.Kind != JsonKind.String || dimension.AsString.Length < 1 || dimension.AsString.Length > 64)
                {
                    error = "invalid step dimension";
                    return GcpError.InvalidArguments;
                }
                step.Dimension = dimension.AsString;
            }
            JsonNode target = node.Get("target");
            if (target != null)
            {
                if (target.Kind != JsonKind.String || target.AsString.Length > 1024)
                {
                    error = "invalid step target";
                    return GcpError.InvalidArguments;
                }
                step.Target = target.AsString;
            }
            JsonNode args = node.Get("args");
            if (args == null) args = JsonNode.Object();
            if (args.Kind != JsonKind.Object) { error = "step args must be an object"; return GcpError.InvalidArguments; }
            if (Depth(args, 1) > MaxDepth) { error = "step args exceed depth 64"; return GcpError.InvalidArguments; }
            step.Args = args;
            JsonNode confirm = node.Get("confirm");
            if (confirm != null)
            {
                if (confirm.Kind != JsonKind.Bool) { error = "step confirm must be boolean"; return GcpError.InvalidArguments; }
                step.Confirm = confirm.AsBool;
            }
            JsonNode asNode = node.Get("as");
            if (asNode != null)
            {
                if (!IsAlias(asNode.AsString) || asNode.Kind != JsonKind.String || !aliases.Add(asNode.AsString))
                {
                    error = "invalid or duplicate step alias";
                    return GcpError.InvalidArguments;
                }
                step.As = asNode.AsString;
            }
            JsonNode flags = node.Get("flags");
            if (flags != null)
            {
                if (flags.Kind != JsonKind.Array) { error = "step flags must be an array"; return GcpError.InvalidArguments; }
                foreach (JsonNode flag in flags.Items)
                {
                    if (flag.Kind != JsonKind.String || flag.AsString.Length < 1 || flag.AsString.Length > 32 ||
                        !Regex.IsMatch(flag.AsString, "^[A-Za-z0-9_-]+$", RegexOptions.CultureInvariant))
                    {
                        error = "invalid step flag";
                        return GcpError.InvalidArguments;
                    }
                    step.Flags.Add(flag.AsString);
                }
            }
            JsonNode backend = node.Get("backend");
            if (backend != null)
            {
                if (backend.Kind != JsonKind.String || backend.AsString != rootBackend)
                {
                    error = "step backend does not match program backend";
                    return GcpError.CapabilityMismatch;
                }
                step.Backend = backend.AsString;
            }
            return GcpError.None;
        }

        public static int Depth(JsonNode node, int current)
        {
            if (current > MaxDepth) return current;
            if (node.Kind == JsonKind.Object)
            {
                int max = current;
                foreach (var pair in node.Members)
                    max = Math.Max(max, Depth(pair.Value, current + 1));
                return max;
            }
            if (node.Kind == JsonKind.Array)
            {
                int max = current;
                foreach (JsonNode item in node.Items)
                    max = Math.Max(max, Depth(item, current + 1));
                return max;
            }
            return current;
        }

        private static bool IsAlias(string text)
        {
            return !string.IsNullOrEmpty(text) && text.Length <= 64 && AliasPattern.IsMatch(text);
        }

        public static JsonNode ResolveArgs(JsonNode args, Dictionary<string, JsonNode> results,
                                           Dictionary<string, string> memoryHandles, out int errorCode,
                                           out string error, int chain)
        {
            errorCode = 0;
            error = "";
            if (chain > MaxReferenceChain)
            {
                errorCode = GcpError.ResultUnknown;
                error = "reference chain exceeds 64";
                return null;
            }
            if (args.Kind == JsonKind.Object)
            {
                JsonNode refNode = args.Get("$ref");
                if (refNode != null)
                {
                    if (args.Count != 1 || refNode.Kind != JsonKind.String)
                    {
                        errorCode = GcpError.InvalidArguments;
                        error = "invalid $ref object";
                        return null;
                    }
                    string name = refNode.AsString;
                    string handle;
                    if (memoryHandles.TryGetValue(name, out handle)) return JsonNode.String(handle);
                    JsonNode target;
                    if (!results.TryGetValue(name, out target))
                    {
                        errorCode = GcpError.ResultUnknown;
                        error = "unknown reference: " + name;
                        return null;
                    }
                    return ResolveArgs(target, results, memoryHandles, out errorCode, out error, chain + 1);
                }
                var copy = JsonNode.Object();
                foreach (var pair in args.Members)
                {
                    JsonNode resolved = ResolveArgs(pair.Value, results, memoryHandles, out errorCode, out error, chain + 1);
                    if (errorCode != 0) return null;
                    copy.Set(pair.Key, resolved);
                }
                return copy;
            }
            if (args.Kind == JsonKind.Array)
            {
                var copy = JsonNode.Array();
                foreach (JsonNode item in args.Items)
                {
                    JsonNode resolved = ResolveArgs(item, results, memoryHandles, out errorCode, out error, chain + 1);
                    if (errorCode != 0) return null;
                    copy.Add(resolved);
                }
                return copy;
            }
            return args;
        }
    }
}
