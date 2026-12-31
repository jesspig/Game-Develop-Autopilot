using System;
using System.Collections.Generic;
using System.Text;

namespace Gda.UnityBridge.Protocol
{
    public static class GcpConstants
    {
        public const int ProtocolVersion = 1;
        public const int MaxUnauthenticatedFrame = 8192;
        public const int MaxAuthenticatedFrame = 4194304;
        public const int MaxConnections = 8;
        public const int MaxInFlight = 16;
        public const int MaxUnauthenticatedConnections = 2;
        public const int MaxAuthFailures = 3;
        public const int AuthFailureBackoffMs = 1000;
        public const int HandshakeTimeoutMs = 5000;
        public const int TraceparentLength = 55;
        public const int MaxParams = 64;
        public const int MaxIdLength = 128;
        public const int DefaultDeadlineMs = 30000;
    }

    public static class GcpError
    {
        public const int None = 0;
        public const int UnsupportedVersion = 6;
        public const int AuthFailed = 7;
        public const int InstanceMismatch = 8;
        public const int ResultUnknown = 9;
        public const int CursorExpired = 10;
        public const int ExportInProgress = 11;
        public const int MainThreadTimeout = 12;
        public const int ConfirmationRequired = 13;
        public const int TaskNotFound = 14;
        public const int BackpressureExceeded = 15;
        public const int DigestMismatch = 16;
        public const int MissingParameter = 17;
        public const int InvalidType = 18;
        public const int UnknownParameter = 19;
        public const int ProjectBusy = 20;
        public const int UnknownAction = 21;
        public const int UnknownDimension = 22;
        public const int InvalidArguments = 23;
        public const int CapabilityMismatch = 24;
    }

    public static class GcpMethods
    {
        public static readonly string[] All =
        {
            "hello", "capabilities.get", "program.run", "task.list", "task.get", "task.cancel",
            "events.subscribe", "events.resume", "events.unsubscribe", "log.subscribe",
            "log.unsubscribe", "trace.get"
        };

        public static bool IsKnown(string method)
        {
            if (method == null) return false;
            foreach (string item in All) if (item == method) return true;
            return false;
        }
    }

    public sealed class GcpEnvelope
    {
        public static JsonNode AuthResponse(string id, int error, string message)
        {
            var obj = JsonNode.Object();
            obj.Set("v", JsonNode.Integer(GcpConstants.ProtocolVersion));
            obj.Set("kind", JsonNode.String("auth_response"));
            obj.Set("id", JsonNode.String(id ?? ""));
            obj.Set("request_id", JsonNode.String(id ?? ""));
            obj.Set("status", JsonNode.String(error == 0 ? "ok" : "error"));
            obj.Set("error", JsonNode.Integer(error));
            obj.Set("error_message", JsonNode.String(message ?? ""));
            return obj;
        }

        public static JsonNode Response(string id, string instanceId, string method, string status,
                                        int error, string message, List<KeyValuePair<string, string>> resultParams,
                                        string requestId = null)
        {
            var obj = JsonNode.Object();
            obj.Set("v", JsonNode.Integer(GcpConstants.ProtocolVersion));
            obj.Set("kind", JsonNode.String("response"));
            obj.Set("id", JsonNode.String(id ?? ""));
            obj.Set("request_id", JsonNode.String(requestId ?? id ?? ""));
            obj.Set("instance_id", JsonNode.String(instanceId ?? ""));
            obj.Set("method", JsonNode.String(method ?? ""));
            obj.Set("status", JsonNode.String(status ?? "error"));
            obj.Set("error", JsonNode.Integer(error));
            obj.Set("error_message", JsonNode.String(message ?? ""));
            var arr = JsonNode.Array();
            if (resultParams != null)
            {
                foreach (var pair in resultParams)
                {
                    var entry = JsonNode.Object();
                    entry.Set("key", JsonNode.String(pair.Key));
                    entry.Set("value", JsonNode.String(pair.Value ?? ""));
                    arr.Add(entry);
                }
            }
            obj.Set("params", arr);
            return obj;
        }

        public static JsonNode Result(string status, string payload, int error, string message,
                                      string artifactId, string taskId)
        {
            var obj = JsonNode.Object();
            obj.Set("status", JsonNode.String(status));
            obj.Set("error", JsonNode.Integer(error));
            obj.Set("error_message", JsonNode.String(message ?? ""));
            obj.Set("payload", JsonNode.String(payload ?? ""));
            obj.Set("artifact_id", JsonNode.String(artifactId ?? ""));
            obj.Set("digest", JsonNode.String(""));
            obj.Set("bytes", JsonNode.Integer(payload == null ? 0 : Encoding.UTF8.GetByteCount(payload)));
            obj.Set("task_id", JsonNode.String(taskId ?? ""));
            return obj;
        }

        public static List<KeyValuePair<string, string>> ResultParams(JsonNode result)
        {
            return new List<KeyValuePair<string, string>>
            {
                new KeyValuePair<string, string>("result", result.Serialize())
            };
        }

        public static string ParamValue(JsonNode request, string key)
        {
            JsonNode parameters = request.Get("params");
            if (parameters == null || parameters.Kind != JsonKind.Array) return null;
            foreach (JsonNode item in parameters.Items)
            {
                JsonNode k = item.Get("key");
                JsonNode v = item.Get("value");
                if (k != null && k.Kind == JsonKind.String && k.AsString == key)
                    return v != null && v.Kind == JsonKind.String ? v.AsString : null;
            }
            return null;
        }

        public static bool IsValidTraceparent(string text)
        {
            if (text == null || text.Length != GcpConstants.TraceparentLength) return false;
            if (!text.StartsWith("00-", StringComparison.Ordinal)) return false;
            if (text[35] != '-' || text[52] != '-') return false;
            bool traceNonZero = false;
            for (int i = 3; i < 35; ++i)
            {
                if (!IsHex(text[i])) return false;
                if (text[i] != '0') traceNonZero = true;
            }
            bool spanNonZero = false;
            for (int i = 36; i < 52; ++i)
            {
                if (!IsHex(text[i])) return false;
                if (text[i] != '0') spanNonZero = true;
            }
            for (int i = 53; i < 55; ++i)
                if (!IsHex(text[i])) return false;
            return traceNonZero && spanNonZero;
        }

        private static bool IsHex(char c)
        {
            return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
        }

        public static int ValidateRequest(JsonNode doc, string instanceId)
        {
            JsonNode v = doc.Get("v");
            if (v == null || v.Kind != JsonKind.Integer || v.AsInteger != GcpConstants.ProtocolVersion)
                return GcpError.UnsupportedVersion;
            JsonNode kind = doc.Get("kind");
            if (kind == null || kind.Kind != JsonKind.String || kind.AsString != "request")
                return GcpError.InvalidType;
            JsonNode id = doc.Get("id");
            if (id == null || id.Kind != JsonKind.String || id.AsString.Length == 0 || id.AsString.Length > GcpConstants.MaxIdLength)
                return GcpError.InvalidType;
            JsonNode inst = doc.Get("instance_id");
            if (inst == null || inst.Kind != JsonKind.String || inst.AsString != instanceId)
                return GcpError.InstanceMismatch;
            JsonNode method = doc.Get("method");
            if (method == null || method.Kind != JsonKind.String || !GcpMethods.IsKnown(method.AsString))
                return GcpError.ResultUnknown;
            JsonNode trace = doc.Get("trace");
            if (trace == null || trace.Kind != JsonKind.Object) return GcpError.MissingParameter;
            JsonNode tp = trace.Get("traceparent");
            if (tp == null || tp.Kind != JsonKind.String || !IsValidTraceparent(tp.AsString))
                return GcpError.InvalidType;
            JsonNode deadline = doc.Get("deadline_ms");
            if (deadline == null || !IsIntegerOrNumber(deadline) || deadline.AsNumber <= 0)
                return GcpError.InvalidType;
            JsonNode parameters = doc.Get("params");
            if (parameters == null || parameters.Kind != JsonKind.Array) return GcpError.MissingParameter;
            if (parameters.Items.Count > GcpConstants.MaxParams) return GcpError.InvalidArguments;
            foreach (JsonNode item in parameters.Items)
            {
                if (item.Kind != JsonKind.Object) return GcpError.InvalidType;
                JsonNode k = item.Get("key");
                JsonNode val = item.Get("value");
                if (k == null || k.Kind != JsonKind.String || k.AsString.Length == 0) return GcpError.InvalidType;
                if (val == null || val.Kind != JsonKind.String) return GcpError.InvalidType;
            }
            return GcpError.None;
        }

        private static bool IsIntegerOrNumber(JsonNode node)
        {
            return node.Kind == JsonKind.Integer || node.Kind == JsonKind.Number;
        }
    }
}
