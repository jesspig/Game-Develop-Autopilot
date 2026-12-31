using System;
using System.Collections.Generic;
using System.Globalization;
using System.Text;

namespace Gda.UnityBridge.Protocol
{
    public enum JsonKind { Null, Bool, Integer, Number, String, Array, Object }

    public sealed class JsonNode
    {
        public JsonKind Kind { get; }
        private readonly bool boolValue;
        private readonly long longValue;
        private readonly double numberValue;
        private readonly string stringValue;
        private readonly List<JsonNode> arrayValue;
        private readonly List<KeyValuePair<string, JsonNode>> objectValue;

        private JsonNode(JsonKind kind, bool b, long l, double d, string s,
                         List<JsonNode> array, List<KeyValuePair<string, JsonNode>> obj)
        {
            Kind = kind;
            boolValue = b;
            longValue = l;
            numberValue = d;
            stringValue = s;
            arrayValue = array;
            objectValue = obj;
        }

        public static JsonNode Null() { return new JsonNode(JsonKind.Null, false, 0, 0, null, null, null); }
        public static JsonNode Bool(bool value) { return new JsonNode(JsonKind.Bool, value, 0, 0, null, null, null); }
        public static JsonNode Integer(long value) { return new JsonNode(JsonKind.Integer, false, value, value, null, null, null); }
        public static JsonNode Number(double value) { return new JsonNode(JsonKind.Number, false, 0, value, null, null, null); }
        public static JsonNode String(string value) { return new JsonNode(JsonKind.String, false, 0, 0, value ?? "", null, null); }
        public static JsonNode Array() { return new JsonNode(JsonKind.Array, false, 0, 0, null, new List<JsonNode>(), null); }
        public static JsonNode Object() { return new JsonNode(JsonKind.Object, false, 0, 0, null, null, new List<KeyValuePair<string, JsonNode>>()); }

        public bool AsBool { get { return boolValue; } }
        public long AsInteger { get { return longValue; } }
        public double AsNumber { get { return Kind == JsonKind.Integer ? (double)longValue : numberValue; } }
        public string AsString { get { return stringValue ?? ""; } }
        public List<JsonNode> Items { get { return arrayValue; } }
        public List<KeyValuePair<string, JsonNode>> Members { get { return objectValue; } }
        public int Count { get { return objectValue != null ? objectValue.Count : (arrayValue != null ? arrayValue.Count : 0); } }

        public JsonNode Get(string key)
        {
            if (objectValue == null || key == null) return null;
            for (int i = 0; i < objectValue.Count; ++i)
                if (objectValue[i].Key == key) return objectValue[i].Value;
            return null;
        }

        public bool Has(string key) { return Get(key) != null; }

        public void Set(string key, JsonNode value)
        {
            if (objectValue == null) throw new InvalidOperationException("not an object");
            for (int i = 0; i < objectValue.Count; ++i)
            {
                if (objectValue[i].Key == key)
                {
                    objectValue[i] = new KeyValuePair<string, JsonNode>(key, value);
                    return;
                }
            }
            objectValue.Add(new KeyValuePair<string, JsonNode>(key, value));
        }

        public void Add(JsonNode item)
        {
            if (arrayValue == null) throw new InvalidOperationException("not an array");
            arrayValue.Add(item);
        }

        public bool IsScalar()
        {
            return Kind == JsonKind.String || Kind == JsonKind.Integer || Kind == JsonKind.Number ||
                   Kind == JsonKind.Bool || Kind == JsonKind.Null;
        }

        public string Serialize()
        {
            var sb = new StringBuilder();
            WriteTo(sb, this, 0);
            return sb.ToString();
        }

        private static void WriteTo(StringBuilder sb, JsonNode node, int depth)
        {
            if (depth > 128) throw new FormatException("json depth limit exceeded");
            switch (node.Kind)
            {
                case JsonKind.Null: sb.Append("null"); break;
                case JsonKind.Bool: sb.Append(node.boolValue ? "true" : "false"); break;
                case JsonKind.Integer: sb.Append(node.longValue.ToString(CultureInfo.InvariantCulture)); break;
                case JsonKind.Number:
                    double d = node.numberValue;
                    if (double.IsNaN(d) || double.IsInfinity(d)) throw new FormatException("non-finite number");
                    sb.Append(d.ToString("R", CultureInfo.InvariantCulture));
                    break;
                case JsonKind.String: AppendString(sb, node.stringValue); break;
                case JsonKind.Array:
                    sb.Append('[');
                    for (int i = 0; i < node.arrayValue.Count; ++i)
                    {
                        if (i > 0) sb.Append(',');
                        WriteTo(sb, node.arrayValue[i], depth + 1);
                    }
                    sb.Append(']');
                    break;
                case JsonKind.Object:
                    sb.Append('{');
                    for (int i = 0; i < node.objectValue.Count; ++i)
                    {
                        if (i > 0) sb.Append(',');
                        AppendString(sb, node.objectValue[i].Key);
                        sb.Append(':');
                        WriteTo(sb, node.objectValue[i].Value, depth + 1);
                    }
                    sb.Append('}');
                    break;
            }
        }

        private static void AppendString(StringBuilder sb, string text)
        {
            sb.Append('"');
            foreach (char ch in text)
            {
                switch (ch)
                {
                    case '"': sb.Append('\\'); sb.Append('"'); break;
                    case '\\': sb.Append("\\\\"); break;
                    case '\b': sb.Append("\\b"); break;
                    case '\f': sb.Append("\\f"); break;
                    case '\n': sb.Append("\\n"); break;
                    case '\r': sb.Append("\\r"); break;
                    case '\t': sb.Append("\\t"); break;
                    default:
                        if (ch < 0x20) sb.Append("\\u").Append(((int)ch).ToString("x4", CultureInfo.InvariantCulture));
                        else sb.Append(ch);
                        break;
                }
            }
            sb.Append('"');
        }

        public static bool TryParse(string text, out JsonNode result, out string error)
        {
            result = null;
            error = "";
            try
            {
                var parser = new Parser(text);
                result = parser.ParseRoot();
                return true;
            }
            catch (FormatException ex)
            {
                error = ex.Message;
                return false;
            }
        }

        private sealed class Parser
        {
            private readonly string text;
            private int pos;

            public Parser(string source) { text = source; pos = 0; }

            public JsonNode ParseRoot()
            {
                Skip();
                JsonNode node = ParseValue(0);
                Skip();
                if (pos != text.Length) throw new FormatException("trailing content at offset " + pos);
                return node;
            }

            private void Skip()
            {
                while (pos < text.Length && (text[pos] == ' ' || text[pos] == '\t' || text[pos] == '\r' || text[pos] == '\n')) ++pos;
            }

            private char Peek()
            {
                if (pos >= text.Length) throw new FormatException("unexpected end of json");
                return text[pos];
            }

            private JsonNode ParseValue(int depth)
            {
                if (depth > 128) throw new FormatException("json depth limit exceeded");
                Skip();
                char c = Peek();
                if (c == '{') return ParseObject(depth + 1);
                if (c == '[') return ParseArray(depth + 1);
                if (c == '"') return JsonNode.String(ParseString());
                if (c == 't') return ParseLiteral("true", JsonNode.Bool(true));
                if (c == 'f') return ParseLiteral("false", JsonNode.Bool(false));
                if (c == 'n') return ParseLiteral("null", JsonNode.Null());
                if (c == '-' || (c >= '0' && c <= '9')) return ParseNumber();
                throw new FormatException("invalid json token at offset " + pos);
            }

            private JsonNode ParseLiteral(string literal, JsonNode value)
            {
                if (pos + literal.Length > text.Length || text.Substring(pos, literal.Length) != literal)
                    throw new FormatException("invalid literal at offset " + pos);
                pos += literal.Length;
                return value;
            }

            private JsonNode ParseObject(int depth)
            {
                ++pos;
                var obj = JsonNode.Object();
                var seen = new HashSet<string>(StringComparer.Ordinal);
                Skip();
                if (Peek() == '}') { ++pos; return obj; }
                while (true)
                {
                    Skip();
                    if (Peek() != '"') throw new FormatException("object key must be string at offset " + pos);
                    string key = ParseString();
                    if (!seen.Add(key)) throw new FormatException("duplicate object key at offset " + pos);
                    Skip();
                    if (Peek() != ':') throw new FormatException("expected colon at offset " + pos);
                    ++pos;
                    obj.Set(key, ParseValue(depth));
                    Skip();
                    char next = Peek();
                    if (next == '}') { ++pos; return obj; }
                    if (next != ',') throw new FormatException("expected comma or brace at offset " + pos);
                    ++pos;
                }
            }

            private JsonNode ParseArray(int depth)
            {
                ++pos;
                var arr = JsonNode.Array();
                Skip();
                if (Peek() == ']') { ++pos; return arr; }
                while (true)
                {
                    arr.Add(ParseValue(depth));
                    Skip();
                    char next = Peek();
                    if (next == ']') { ++pos; return arr; }
                    if (next != ',') throw new FormatException("expected comma or bracket at offset " + pos);
                    ++pos;
                }
            }

            private string ParseString()
            {
                ++pos;
                var sb = new StringBuilder();
                while (true)
                {
                    char c = Peek();
                    ++pos;
                    if (c == '"') return sb.ToString();
                    if (c < 0x20) throw new FormatException("unescaped control character in string");
                    if (c != '\\') { sb.Append(c); continue; }
                    char esc = Peek();
                    ++pos;
                    switch (esc)
                    {
                        case '"': sb.Append('"'); break;
                        case '\\': sb.Append('\\'); break;
                        case '/': sb.Append('/'); break;
                        case 'b': sb.Append('\b'); break;
                        case 'f': sb.Append('\f'); break;
                        case 'n': sb.Append('\n'); break;
                        case 'r': sb.Append('\r'); break;
                        case 't': sb.Append('\t'); break;
                        case 'u':
                            int code = ReadHex4();
                            if (code >= 0xD800 && code <= 0xDBFF)
                            {
                                if (pos + 2 > text.Length || text[pos] != '\\' || text[pos + 1] != 'u')
                                    throw new FormatException("unpaired surrogate at offset " + pos);
                                pos += 2;
                                int low = ReadHex4();
                                if (low < 0xDC00 || low > 0xDFFF) throw new FormatException("invalid surrogate pair");
                                sb.Append((char)code);
                                sb.Append((char)low);
                            }
                            else if (code >= 0xDC00 && code <= 0xDFFF) throw new FormatException("unpaired surrogate");
                            else sb.Append((char)code);
                            break;
                        default: throw new FormatException("invalid escape at offset " + pos);
                    }
                }
            }

            private int ReadHex4()
            {
                if (pos + 4 > text.Length) throw new FormatException("truncated unicode escape");
                int value = 0;
                for (int i = 0; i < 4; ++i)
                {
                    char c = text[pos++];
                    value <<= 4;
                    if (c >= '0' && c <= '9') value += c - '0';
                    else if (c >= 'a' && c <= 'f') value += c - 'a' + 10;
                    else if (c >= 'A' && c <= 'F') value += c - 'A' + 10;
                    else throw new FormatException("invalid hex digit at offset " + pos);
                }
                return value;
            }

            private JsonNode ParseNumber()
            {
                int start = pos;
                if (text[pos] == '-') ++pos;
                if (pos >= text.Length) throw new FormatException("invalid number");
                if (text[pos] == '0') ++pos;
                else if (text[pos] >= '1' && text[pos] <= '9')
                {
                    while (pos < text.Length && text[pos] >= '0' && text[pos] <= '9') ++pos;
                }
                else throw new FormatException("invalid number at offset " + pos);
                bool floating = false;
                if (pos < text.Length && text[pos] == '.')
                {
                    floating = true;
                    ++pos;
                    if (pos >= text.Length || text[pos] < '0' || text[pos] > '9') throw new FormatException("invalid fraction");
                    while (pos < text.Length && text[pos] >= '0' && text[pos] <= '9') ++pos;
                }
                if (pos < text.Length && (text[pos] == 'e' || text[pos] == 'E'))
                {
                    floating = true;
                    ++pos;
                    if (pos < text.Length && (text[pos] == '+' || text[pos] == '-')) ++pos;
                    if (pos >= text.Length || text[pos] < '0' || text[pos] > '9') throw new FormatException("invalid exponent");
                    while (pos < text.Length && text[pos] >= '0' && text[pos] <= '9') ++pos;
                }
                string token = text.Substring(start, pos - start);
                if (!floating)
                {
                    long parsed;
                    if (long.TryParse(token, NumberStyles.AllowLeadingSign, CultureInfo.InvariantCulture, out parsed))
                        return JsonNode.Integer(parsed);
                }
                double number;
                if (!double.TryParse(token, NumberStyles.Float, CultureInfo.InvariantCulture, out number) || double.IsNaN(number) || double.IsInfinity(number))
                    throw new FormatException("number out of range");
                return JsonNode.Number(number);
            }
        }
    }
}
