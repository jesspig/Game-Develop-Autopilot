using System;
using System.Collections.Generic;
using System.Text.RegularExpressions;

namespace Gda.UnityBridge.Protocol
{
    public sealed class SchemaResult
    {
        public int ErrorCode;
        public string FieldPath;
        public string Message;
        public static SchemaResult Ok() { return new SchemaResult { ErrorCode = 0, FieldPath = "", Message = "" }; }
        public static SchemaResult Fail(int code, string path, string message)
        {
            return new SchemaResult { ErrorCode = code, FieldPath = path ?? "", Message = message ?? "" };
        }
    }

    public static class GcpSchema
    {
        private static readonly HashSet<string> Allowed = new HashSet<string>(StringComparer.Ordinal)
        {
            "type", "required", "properties", "items", "enum", "minimum", "maximum",
            "minLength", "maxLength", "pattern", "additionalProperties"
        };

        private static readonly HashSet<string> Types = new HashSet<string>(StringComparer.Ordinal)
        {
            "string", "integer", "number", "boolean", "object", "array", "null"
        };

        public static SchemaResult ValidateSchema(JsonNode schema, string path)
        {
            if (schema == null || schema.Kind != JsonKind.Object)
                return SchemaResult.Fail(GcpError.InvalidArguments, path, "schema must be an object");
            foreach (var member in schema.Members)
                if (!Allowed.Contains(member.Key))
                    return SchemaResult.Fail(GcpError.InvalidArguments, path + "." + member.Key, "disallowed schema keyword");
            JsonNode type = schema.Get("type");
            if (type == null || type.Kind != JsonKind.String || !Types.Contains(type.AsString))
                return SchemaResult.Fail(GcpError.InvalidArguments, path + ".type", "invalid schema type");
            string kind = type.AsString;
            JsonNode properties = schema.Get("properties");
            JsonNode required = schema.Get("required");
            if (kind == "object")
            {
                if (properties != null)
                {
                    if (properties.Kind != JsonKind.Object)
                        return SchemaResult.Fail(GcpError.InvalidArguments, path + ".properties", "properties must be an object");
                    foreach (var pair in properties.Members)
                    {
                        if (pair.Key.Length == 0 || pair.Key.Length > 64)
                            return SchemaResult.Fail(GcpError.InvalidArguments, path + ".properties", "invalid property name");
                        SchemaResult child = ValidateSchema(pair.Value, path + ".properties." + pair.Key);
                        if (child.ErrorCode != 0) return child;
                    }
                }
                if (required != null)
                {
                    if (required.Kind != JsonKind.Array)
                        return SchemaResult.Fail(GcpError.InvalidArguments, path + ".required", "required must be an array");
                    var seen = new HashSet<string>(StringComparer.Ordinal);
                    foreach (JsonNode item in required.Items)
                    {
                        if (item.Kind != JsonKind.String || properties == null || properties.Get(item.AsString) == null || !seen.Add(item.AsString))
                            return SchemaResult.Fail(GcpError.InvalidArguments, path + ".required", "required key not declared or duplicated");
                    }
                }
                JsonNode additional = schema.Get("additionalProperties");
                if (additional != null && (additional.Kind != JsonKind.Bool))
                    return SchemaResult.Fail(GcpError.InvalidArguments, path + ".additionalProperties", "must be boolean");
                if (additional == null || !additional.AsBool)
                {
                    if (properties != null)
                    {
                        foreach (var pair in properties.Members)
                        {
                            JsonNode child = pair.Value.Get("additionalProperties");
                            if (child != null && (!child.AsBool && child.Kind == JsonKind.Bool))
                                return SchemaResult.Fail(GcpError.InvalidArguments, path + ".properties", "nested object rule invalid");
                        }
                    }
                }
            }
            else
            {
                if (properties != null || required != null || schema.Get("additionalProperties") != null)
                    return SchemaResult.Fail(GcpError.InvalidArguments, path, "object-only keywords used on " + kind);
            }
            if (kind == "array")
            {
                JsonNode items = schema.Get("items");
                if (items == null) return SchemaResult.Fail(GcpError.InvalidArguments, path + ".items", "items required");
                SchemaResult child = ValidateSchema(items, path + ".items");
                if (child.ErrorCode != 0) return child;
            }
            else if (schema.Get("items") != null)
                return SchemaResult.Fail(GcpError.InvalidArguments, path + ".items", "items used on non-array");

            foreach (string key in new[] { "minimum", "maximum" })
            {
                JsonNode bound = schema.Get(key);
                if (bound == null) continue;
                if (kind != "integer" && kind != "number")
                    return SchemaResult.Fail(GcpError.InvalidArguments, path + "." + key, "bound on non-numeric type");
                if (bound.Kind != JsonKind.Integer && bound.Kind != JsonKind.Number)
                    return SchemaResult.Fail(GcpError.InvalidArguments, path + "." + key, "bound must be numeric");
            }
            JsonNode min = schema.Get("minimum");
            JsonNode max = schema.Get("maximum");
            if (min != null && max != null && min.AsNumber > max.AsNumber)
                return SchemaResult.Fail(GcpError.InvalidArguments, path, "minimum exceeds maximum");

            foreach (string key in new[] { "minLength", "maxLength" })
            {
                JsonNode bound = schema.Get(key);
                if (bound == null) continue;
                if (kind != "string" || bound.Kind != JsonKind.Integer || bound.AsInteger < 0)
                    return SchemaResult.Fail(GcpError.InvalidArguments, path + "." + key, "invalid string bound");
            }
            JsonNode minLen = schema.Get("minLength");
            JsonNode maxLen = schema.Get("maxLength");
            if (minLen != null && maxLen != null && minLen.AsInteger > maxLen.AsInteger)
                return SchemaResult.Fail(GcpError.InvalidArguments, path, "minLength exceeds maxLength");

            JsonNode pattern = schema.Get("pattern");
            if (pattern != null)
            {
                if (kind != "string" || pattern.Kind != JsonKind.String || pattern.AsString.Length > 256 ||
                    pattern.AsString.Contains("(?<") || pattern.AsString.Contains("\\"))
                    return SchemaResult.Fail(GcpError.InvalidArguments, path + ".pattern", "invalid pattern");
                try { new Regex(pattern.AsString, RegexOptions.CultureInvariant); }
                catch (Exception) { return SchemaResult.Fail(GcpError.InvalidArguments, path + ".pattern", "uncompilable pattern"); }
            }

            JsonNode en = schema.Get("enum");
            if (en != null)
            {
                if (en.Kind != JsonKind.Array || en.Items.Count == 0)
                    return SchemaResult.Fail(GcpError.InvalidArguments, path + ".enum", "enum must be non-empty array");
                var seen = new HashSet<string>(StringComparer.Ordinal);
                foreach (JsonNode item in en.Items)
                {
                    if (!MatchesType(item, kind))
                        return SchemaResult.Fail(GcpError.InvalidArguments, path + ".enum", "enum element type mismatch");
                    if (!seen.Add(item.Serialize()))
                        return SchemaResult.Fail(GcpError.InvalidArguments, path + ".enum", "duplicate enum element");
                }
            }
            return SchemaResult.Ok();
        }

        public static SchemaResult ValidateValue(JsonNode schema, JsonNode value, string path)
        {
            string expected = schema.Get("type").AsString;
            if (!MatchesType(value, expected))
                return SchemaResult.Fail(GcpError.InvalidArguments, path, "type mismatch, expected " + expected);
            switch (expected)
            {
                case "object":
                {
                    JsonNode properties = schema.Get("properties");
                    JsonNode required = schema.Get("required");
                    JsonNode additional = schema.Get("additionalProperties");
                    bool allowExtra = additional != null && additional.AsBool;
                    foreach (var pair in value.Members)
                    {
                        if (properties != null && properties.Get(pair.Key) != null) continue;
                        if (!allowExtra)
                            return SchemaResult.Fail(GcpError.InvalidArguments, path + "." + pair.Key, "additional property not allowed");
                    }
                    if (required != null)
                    {
                        foreach (JsonNode key in required.Items)
                            if (value.Get(key.AsString) == null)
                                return SchemaResult.Fail(GcpError.InvalidArguments, path + "." + key.AsString, "required property missing");
                    }
                    if (properties != null)
                    {
                        foreach (var pair in value.Members)
                        {
                            JsonNode sub = properties.Get(pair.Key);
                            if (sub == null) continue;
                            SchemaResult child = ValidateValue(sub, pair.Value, path + "." + pair.Key);
                            if (child.ErrorCode != 0) return child;
                        }
                    }
                    break;
                }
                case "array":
                {
                    JsonNode items = schema.Get("items");
                    for (int i = 0; i < value.Items.Count; ++i)
                    {
                        SchemaResult child = ValidateValue(items, value.Items[i], path + "[" + i + "]");
                        if (child.ErrorCode != 0) return child;
                    }
                    break;
                }
                default:
                {
                    JsonNode en = schema.Get("enum");
                    if (en != null)
                    {
                        bool found = false;
                        foreach (JsonNode opt in en.Items) if (opt.Serialize() == value.Serialize()) { found = true; break; }
                        if (!found) return SchemaResult.Fail(GcpError.InvalidArguments, path, "value not in enum");
                    }
                    JsonNode min = schema.Get("minimum");
                    if (min != null && value.AsNumber < min.AsNumber)
                        return SchemaResult.Fail(GcpError.InvalidArguments, path, "below minimum");
                    JsonNode max = schema.Get("maximum");
                    if (max != null && value.AsNumber > max.AsNumber)
                        return SchemaResult.Fail(GcpError.InvalidArguments, path, "above maximum");
                    if (expected == "string")
                    {
                        int length = CodePointLength(value.AsString);
                        JsonNode minLen = schema.Get("minLength");
                        JsonNode maxLen = schema.Get("maxLength");
                        if (minLen != null && length < minLen.AsInteger)
                            return SchemaResult.Fail(GcpError.InvalidArguments, path, "below minLength");
                        if (maxLen != null && length > maxLen.AsInteger)
                            return SchemaResult.Fail(GcpError.InvalidArguments, path, "above maxLength");
                        JsonNode pattern = schema.Get("pattern");
                        if (pattern != null && !Regex.IsMatch(value.AsString, pattern.AsString, RegexOptions.CultureInvariant))
                            return SchemaResult.Fail(GcpError.InvalidArguments, path, "pattern mismatch");
                    }
                    break;
                }
            }
            return SchemaResult.Ok();
        }

        public static bool DeepEquals(JsonNode left, JsonNode right)
        {
            if (left == null || right == null) return left == right;
            if (left.Kind != right.Kind) return false;
            if (left.Kind == JsonKind.Object)
            {
                if (left.Count != right.Count) return false;
                foreach (var pair in left.Members)
                {
                    JsonNode other = right.Get(pair.Key);
                    if (other == null || !DeepEquals(pair.Value, other)) return false;
                }
                return true;
            }
            if (left.Kind == JsonKind.Array)
            {
                if (left.Items.Count != right.Items.Count) return false;
                for (int i = 0; i < left.Items.Count; ++i)
                    if (!DeepEquals(left.Items[i], right.Items[i])) return false;
                return true;
            }
            return left.Serialize() == right.Serialize();
        }

        public static JsonNode Merge(JsonNode actionSchema, JsonNode dimensionSchema)
        {
            var merged = JsonNode.Object();
            merged.Set("type", JsonNode.String("object"));
            merged.Set("additionalProperties", JsonNode.Bool(false));
            var props = JsonNode.Object();
            var required = new HashSet<string>(StringComparer.Ordinal);
            foreach (JsonNode source in new[] { actionSchema, dimensionSchema })
            {
                JsonNode p = source.Get("properties");
                if (p != null)
                {
                    foreach (var pair in p.Members)
                    {
                        JsonNode existing = props.Get(pair.Key);
                        if (existing != null && !DeepEquals(existing, pair.Value)) return null;
                        if (existing == null) props.Set(pair.Key, pair.Value);
                    }
                }
                JsonNode r = source.Get("required");
                if (r != null) foreach (JsonNode item in r.Items) required.Add(item.AsString);
            }
            merged.Set("properties", props);
            var reqArray = JsonNode.Array();
            var sorted = new List<string>(required);
            sorted.Sort(StringComparer.Ordinal);
            foreach (string key in sorted) reqArray.Add(JsonNode.String(key));
            merged.Set("required", reqArray);
            return merged;
        }

        private static int CodePointLength(string text)
        {
            int count = 0;
            for (int i = 0; i < text.Length; ++i)
            {
                char c = text[i];
                if (c >= 0xDC00 && c <= 0xDFFF) continue;
                ++count;
            }
            return count;
        }

        private static bool MatchesType(JsonNode value, string expected)
        {
            switch (expected)
            {
                case "null": return value.Kind == JsonKind.Null;
                case "boolean": return value.Kind == JsonKind.Bool;
                case "string": return value.Kind == JsonKind.String;
                case "object": return value.Kind == JsonKind.Object;
                case "array": return value.Kind == JsonKind.Array;
                case "integer": return value.Kind == JsonKind.Integer;
                case "number": return value.Kind == JsonKind.Integer || value.Kind == JsonKind.Number;
                default: return false;
            }
        }
    }
}
