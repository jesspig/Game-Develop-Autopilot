using System;
using System.Collections.Generic;
using System.IO;
using System.Net;
using System.Net.Sockets;
using System.Reflection;
using System.Text;
using System.Threading;

namespace Gda.UnityBridge.Protocol
{
    public static class Smoke
    {
        private static int checks;
        private const string Trace = "00-4bf92f3577b34da6a3ce929d0e0e4736-00f067aa0ba902b7-01";

        private static void Check(bool ok, string label)
        {
            if (!ok) throw new Exception("parity check failed: " + label);
            ++checks;
        }

        private static JsonNode Load(string root, string name)
        {
            string text = File.ReadAllText(Path.Combine(root, name), Encoding.UTF8);
            JsonNode doc;
            string error;
            if (!JsonNode.TryParse(text, out doc, out error)) throw new Exception("parse " + name + ": " + error);
            return doc;
        }

        private static JsonNode RequestFrame(string instanceId, string method, string programText)
        {
            var obj = JsonNode.Object();
            obj.Set("v", JsonNode.Integer(GcpConstants.ProtocolVersion));
            obj.Set("kind", JsonNode.String("request"));
            obj.Set("id", JsonNode.String("gda-parity-1"));
            obj.Set("instance_id", JsonNode.String(instanceId));
            obj.Set("method", JsonNode.String(method));
            var parameters = JsonNode.Array();
            if (programText != null)
            {
                var pair = JsonNode.Object();
                pair.Set("key", JsonNode.String("program"));
                pair.Set("value", JsonNode.String(programText));
                parameters.Add(pair);
            }
            obj.Set("params", parameters);
            var trace = JsonNode.Object();
            trace.Set("traceparent", JsonNode.String(Trace));
            obj.Set("trace", trace);
            obj.Set("deadline_ms", JsonNode.Integer(GcpConstants.DefaultDeadlineMs));
            return obj;
        }

        private static JsonNode StubCatalog(string instanceId)
        {
            return LoadJson("{\"surface\":\"actions\",\"protocol_version\":1,\"instance_id\":\"" + instanceId +
                "\",\"backend\":\"unity\",\"backend_version\":\"test\",\"confirmation_default\":\"optional\"," +
                "\"sensitive_dimensions\":[],\"actions\":[" +
                "{\"name\":\"SceneCreateObject\",\"description\":\"Create object\",\"read_only\":false,\"confirmation\":\"required\"," +
                "\"input_schema\":{\"type\":\"object\",\"properties\":{},\"additionalProperties\":false}," +
                "\"dimensions\":[{\"name\":\"scene\",\"description\":\"Active scene\",\"target_required\":false," +
                "\"input_schema\":{\"type\":\"object\",\"properties\":{\"name\":{\"type\":\"string\"}},\"required\":[\"name\"],\"additionalProperties\":false}}]}," +
                "{\"name\":\"GameObjectRead\",\"description\":\"Read object\",\"read_only\":true," +
                "\"input_schema\":{\"type\":\"object\",\"properties\":{},\"additionalProperties\":false}," +
                "\"dimensions\":[{\"name\":\"game_object\",\"description\":\"Object path\",\"target_required\":false," +
                "\"input_schema\":{\"type\":\"object\",\"properties\":{\"created\":{\"type\":\"boolean\"},\"name\":{\"type\":\"string\"},\"handle\":{\"type\":\"string\"}},\"required\":[\"handle\"],\"additionalProperties\":false}}]}]," +
                "\"extensions\":{\"capabilities\":{\"methods\":[\"hello\",\"capabilities.get\",\"program.run\",\"task.list\",\"task.get\",\"task.cancel\",\"events.subscribe\",\"events.resume\",\"events.unsubscribe\",\"log.subscribe\",\"log.unsubscribe\",\"trace.get\"],\"features\":[]}}}");
        }

        private static JsonNode LoadJson(string text)
        {
            JsonNode doc;
            string error;
            if (!JsonNode.TryParse(text, out doc, out error)) throw new Exception(error);
            return doc;
        }

        private sealed class StubActionHost : IGcpActionHost
        {
            public CatalogSpec Catalog { get; private set; }
            public string InstanceId { get { return "unity-parity-test"; } }
            public bool ExportInProgress { get { return false; } }

            public StubActionHost(CatalogSpec catalog) { Catalog = catalog; }

            public GcpActionOutcome Execute(ProgramStep step, string dimensionName, JsonNode args, string traceparent)
            {
                if (step.Action == "SceneCreateObject")
                {
                    var data = JsonNode.Object();
                    data.Set("created", JsonNode.Bool(true));
                    data.Set("name", JsonNode.String(args.Get("name").AsString));
                    data.Set("handle", JsonNode.String("unity-go-stub:1"));
                    return GcpActionOutcome.Ok(data);
                }
                if (step.Action == "GameObjectRead")
                {
                    if (args.Get("handle").AsString == "unity-go-missing")
                        return GcpActionOutcome.Fail(GcpError.ResultUnknown, "missing object");
                    var data = JsonNode.Object();
                    data.Set("handle", JsonNode.String(args.Get("handle").AsString));
                    data.Set("property", JsonNode.String("name"));
                    data.Set("value", JsonNode.String("StubObject"));
                    return GcpActionOutcome.Ok(data);
                }
                return GcpActionOutcome.Fail(GcpError.UnknownAction, "unknown action: " + step.Action);
            }
        }

        private static void VerifyProtocolFixtures(string root)
        {
            JsonNode protocol = Load(root, "protocol.json");
            Check(protocol.Get("envelope_version").AsInteger == GcpConstants.ProtocolVersion, "envelope_version");
            Check(protocol.Get("default_deadline_ms").AsInteger == GcpConstants.DefaultDeadlineMs, "default_deadline_ms");
            Check(protocol.Get("max_param_count").AsInteger == GcpConstants.MaxParams, "max_param_count");
            Check(protocol.Get("max_id_length").AsInteger == GcpConstants.MaxIdLength, "max_id_length");
            Check(protocol.Get("traceparent_length").AsInteger == GcpConstants.TraceparentLength, "traceparent_length");
            Check(protocol.Get("ipc_protocol").AsString == "gcp-native", "ipc_protocol");
            Check(protocol.Get("ipc_framing").AsString == "length-prefixed-json", "ipc_framing");
            Check(protocol.Get("handshake_protocol_version").AsString == "1", "handshake_protocol_version");

            var expected = new Dictionary<string, int>
            {
                { "unsupported_version", GcpError.UnsupportedVersion },
                { "auth_failed", GcpError.AuthFailed },
                { "instance_mismatch", GcpError.InstanceMismatch },
                { "result_unknown", GcpError.ResultUnknown },
                { "cursor_expired", GcpError.CursorExpired },
                { "export_in_progress", GcpError.ExportInProgress },
                { "main_thread_timeout", GcpError.MainThreadTimeout },
                { "confirmation_required", GcpError.ConfirmationRequired },
                { "task_not_found", GcpError.TaskNotFound },
                { "backpressure_exceeded", GcpError.BackpressureExceeded },
                { "digest_mismatch", GcpError.DigestMismatch },
                { "missing_parameter", GcpError.MissingParameter },
                { "invalid_type", GcpError.InvalidType },
                { "unknown_parameter", GcpError.UnknownParameter },
                { "project_busy", GcpError.ProjectBusy },
                { "unknown_action", GcpError.UnknownAction },
                { "unknown_dimension", GcpError.UnknownDimension },
                { "invalid_arguments", GcpError.InvalidArguments },
                { "capability_mismatch", GcpError.CapabilityMismatch }
            };
            JsonNode codes = protocol.Get("error_codes");
            Check(codes.Count == expected.Count, "error_codes count");
            foreach (var pair in expected)
                Check(codes.Get(pair.Key).AsInteger == pair.Value, "error_code " + pair.Key);

            JsonNode errorCodes = Load(root, "error_codes.json");
            var exitCodes = new Dictionary<string, int>
            {
                { "0", 0 }, { "1", 1 }, { "6", 2 }, { "7", 2 }, { "8", 2 }, { "9", 1 },
                { "10", 2 }, { "11", 2 }, { "12", 2 }, { "13", 4 }, { "14", 1 }, { "15", 2 },
                { "16", 1 }, { "17", 1 }, { "18", 1 }, { "19", 1 }, { "20", 2 }, { "21", 3 },
                { "22", 3 }, { "23", 3 }, { "24", 2 }, { "-32000", 1 }, { "-32602", 1 }, { "-32601", 1 }
            };
            Check(errorCodes.Count == 24, "error_codes fixture count");
            foreach (var pair in exitCodes)
                Check(errorCodes.Get(pair.Key).AsInteger == pair.Value, "exit_code " + pair.Key);
            foreach (var pair in expected)
                Check(errorCodes.Get(codes.Get(pair.Key).AsInteger.ToString()) != null,
                    "exit_code declared for " + pair.Key);
        }

        private static void VerifyAuthFixtures(string root)
        {
            JsonNode authRequest = Load(root, "auth_request.json");
            Check(authRequest.Get("v").AsInteger == GcpConstants.ProtocolVersion, "auth_request v");
            Check(authRequest.Get("kind").AsString == "auth", "auth_request kind");
            Check(authRequest.Get("params").Get("gda_token").AsString == "test-token", "auth_request token");

            JsonNode authOk = Load(root, "auth_response.json");
            JsonNode builtOk = GcpEnvelope.AuthResponse("auth-1", 0, "");
            Check(builtOk.Serialize() == authOk.Serialize(), "auth_response ok");

            JsonNode authReject = Load(root, "auth_reject.json");
            JsonNode builtReject = GcpEnvelope.AuthResponse("auth-1", GcpError.AuthFailed, "IPC token rejected");
            Check(builtReject.Serialize() == authReject.Serialize(), "auth_response reject");
        }

        private static void VerifyRequestAndResultFixtures(string root)
        {
            JsonNode run = Load(root, "program_run.json");
            string instanceId = run.Get("instance_id").AsString;
            Check(GcpEnvelope.ValidateRequest(run, instanceId) == GcpError.None, "program_run request envelope");
            Check(GcpEnvelope.ValidateRequest(run, "other-instance") == GcpError.InstanceMismatch, "instance_mismatch");
            Check(GcpEnvelope.ParamValue(run, "program").Contains("\"steps\""), "program_run program param");
            Check(GcpMethods.All.Length == 12, "twelve control methods");
            foreach (string method in GcpMethods.All) Check(GcpMethods.IsKnown(method), "method " + method);
            Check(GcpEnvelope.IsValidTraceparent(Trace), "traceparent valid");
            Check(!GcpEnvelope.IsValidTraceparent("00-short"), "traceparent invalid");
            Check(GcpEnvelope.IsValidTraceparent("00-4BF92F3577B34DA6A3CE929D0E0E4736-00F067AA0BA902B7-01"),
                "traceparent uppercase hex");
            Check(!GcpEnvelope.IsValidTraceparent("00-00000000000000000000000000000000-0000000000000000-01"),
                "traceparent all zero rejected");
            Check(!GcpEnvelope.IsValidTraceparent("00-00000000000000000000000000000001-0000000000000000-01"),
                "traceparent zero span rejected");
            Check(!GcpEnvelope.IsValidTraceparent("00-00000000000000000000000000000000-0000000000000001-01"),
                "traceparent zero trace rejected");
            JsonNode zeroTrace = RequestFrame(instanceId, "hello", null);
            zeroTrace.Get("trace").Set("traceparent", JsonNode.String("00-00000000000000000000000000000000-0000000000000000-01"));
            Check(GcpEnvelope.ValidateRequest(zeroTrace, instanceId) == GcpError.InvalidType,
                "zero traceparent request rejected");
            JsonNode unknownRequest = RequestFrame(instanceId, "not.a.method", null);
            Check(GcpEnvelope.ValidateRequest(unknownRequest, instanceId) == GcpError.ResultUnknown,
                "unknown method envelope error code");

            JsonNode ok = Load(root, "result_ok.json");
            JsonNode result = GcpEnvelope.Result("ok", "{\"ok\":true,\"value\":\"Root\"}", 0, "", "gda-call-1", "");
            Check(result.Get("status").AsString == "ok", "result_ok status");
            Check(result.Get("payload").AsString == "{\"ok\":true,\"value\":\"Root\"}", "result_ok payload");
            Check(result.Get("bytes").AsInteger == 26, "result_ok bytes");
            JsonNode okResponse = GcpEnvelope.Response("r-gda-call-1", instanceId, "program.run", "ok", 0, "",
                GcpEnvelope.ResultParams(result));
            Check(okResponse.Get("status").AsString == ok.Get("status").AsString, "result_ok response status");
            Check(okResponse.Get("method").AsString == ok.Get("method").AsString, "result_ok response method");
            Check(okResponse.Get("params").Items[0].Get("key").AsString == "result", "result_ok param key");

            JsonNode errorFixture = Load(root, "result_error.json");
            JsonNode errorResponse = GcpEnvelope.Response("r-gda-call-1", instanceId, "program.run", "error", 13,
                "risk ack required", null, "gda-call-1");
            Check(errorResponse.Serialize() == errorFixture.Serialize(), "result_error response");
        }

        private static void VerifyComposition(string instanceId)
        {
            string catalogError;
            CatalogSpec catalog = GcpCatalog.Parse(StubCatalog(instanceId), instanceId, out catalogError);
            Check(catalog != null, "catalog parse: " + catalogError);
            Check(catalog.Actions.Count == 2, "catalog action count");
            var dispatcher = new GcpDispatcher(new StubActionHost(catalog));

            string combined = "{\"v\":1,\"backend\":\"unity\",\"steps\":[" +
                "{\"action\":\"SceneCreateObject\",\"dimension\":\"scene\",\"args\":{\"name\":\"StubObject\"},\"confirm\":true,\"as\":\"created\"}," +
                "{\"action\":\"GameObjectRead\",\"dimension\":\"game_object\",\"args\":{\"$ref\":\"created\"}}" +
                "],\"memory\":[{\"as\":\"handle_alias\",\"from\":\"created\"}]}";
            JsonNode response = dispatcher.Dispatch(RequestFrame(instanceId, "program.run", combined));
            Check(response.Get("status").AsString == "ok", "combined program status: " + response.Serialize());
            JsonNode records = LoadJson(LoadJson(response.Get("params").Items[0].Get("value").AsString).Get("payload").AsString);
            Check(records.Items.Count == 2, "combined program step count");
            Check(records.Items[0].Get("data").Get("handle").AsString == "unity-go-stub:1", "combined first step handle");
            Check(records.Items[1].Get("data").Get("handle").AsString == "unity-go-stub:1", "combined $ref resolution");

            string memoryProgram = "{\"v\":1,\"backend\":\"unity\",\"steps\":[" +
                "{\"action\":\"SceneCreateObject\",\"dimension\":\"scene\",\"args\":{\"name\":\"StubObject\"},\"confirm\":true,\"as\":\"created\"}," +
                "{\"action\":\"GameObjectRead\",\"dimension\":\"game_object\",\"args\":{\"handle\":{\"$ref\":\"handle_alias\"}}}" +
                "],\"memory\":[{\"as\":\"handle_alias\",\"from\":\"created\"}]}";
            JsonNode memoryResponse = dispatcher.Dispatch(RequestFrame(instanceId, "program.run", memoryProgram));
            Check(memoryResponse.Get("status").AsString == "ok", "memory alias program status");
            JsonNode memoryRecords = LoadJson(LoadJson(memoryResponse.Get("params").Items[0].Get("value").AsString).Get("payload").AsString);
            Check(memoryRecords.Items[1].Get("data").Get("handle").AsString == "unity-go-stub:1", "memory alias resolution");

            string unconfirmed = "{\"v\":1,\"backend\":\"unity\",\"steps\":[" +
                "{\"action\":\"SceneCreateObject\",\"dimension\":\"scene\",\"args\":{\"name\":\"StubObject\"}}]}";
            JsonNode denied = dispatcher.Dispatch(RequestFrame(instanceId, "program.run", unconfirmed));
            Check(denied.Get("status").AsString == "error", "confirmation gate status");
            Check(denied.Get("error").AsInteger == GcpError.ConfirmationRequired, "confirmation gate error code");

            JsonNode capabilities = dispatcher.Dispatch(RequestFrame(instanceId, "capabilities.get", null));
            Check(capabilities.Get("status").AsString == "ok", "capabilities status");
            JsonNode catalogResult = LoadJson(capabilities.Get("params").Items[0].Get("value").AsString);
            Check(catalogResult.Get("protocol_version").AsInteger == GcpConstants.ProtocolVersion, "capabilities catalog version");
            Check(catalogResult.Get("instance_id").AsString == instanceId, "capabilities catalog instance");
            Check(catalogResult.Get("extensions").Get("capabilities").Get("methods").Items.Count == 12, "capabilities catalog methods");
        }

        private static void VerifyFailureAndParity(string instanceId)
        {
            string catalogError;
            CatalogSpec catalog = GcpCatalog.Parse(StubCatalog(instanceId), instanceId, out catalogError);
            Check(catalog != null, "parity catalog: " + catalogError);
            var dispatcher = new GcpDispatcher(new StubActionHost(catalog));

            string failing = "{\"v\":1,\"backend\":\"unity\",\"steps\":[" +
                "{\"action\":\"SceneCreateObject\",\"dimension\":\"scene\",\"args\":{\"name\":\"StubObject\"},\"confirm\":true,\"as\":\"created\"}," +
                "{\"action\":\"GameObjectRead\",\"backend\":\"unity\",\"dimension\":\"game_object\",\"args\":{\"handle\":\"unity-go-missing\"}}" +
                "]}";
            JsonNode failed = dispatcher.Dispatch(RequestFrame(instanceId, "program.run", failing));
            Check(failed.Get("status").AsString == "error", "failed program status");
            Check(failed.Get("error").AsInteger == GcpError.ResultUnknown, "failed program error code");
            JsonNode failedRecords = LoadJson(failed.Get("error_message").AsString);
            Check(failedRecords.Items.Count == 2, "failed program records in error_message");
            Check(failedRecords.Items[0].Get("status").AsString == "ok", "failed program first step ok");
            Check(failedRecords.Items[0].Get("step_index").AsInteger == 0, "failed program first step index");
            Check(failedRecords.Items[0].Get("completed_steps").AsInteger == 1, "failed program first step completed_steps");
            JsonNode failedStep = failedRecords.Items[1];
            Check(failedStep.Get("status").AsString == "error", "failed step status");
            Check(failedStep.Get("step_index").AsInteger == 1, "failed step index");
            Check(failedStep.Get("backend").AsString == "unity", "failed step backend");
            Check(failedStep.Get("action").AsString == "GameObjectRead", "failed step action");
            Check(failedStep.Get("dimension").AsString == "game_object", "failed step dimension");
            Check(failedStep.Get("error_code").AsInteger == GcpError.ResultUnknown, "failed step error_code");
            Check(failedStep.Get("error_message").AsString == "missing object", "failed step error_message");
            Check(failedStep.Get("completed_steps").AsInteger == 1, "failed step completed_steps");
            Check(failedStep.Get("trace").Get("traceparent").AsString == Trace, "failed step traceparent");
            JsonNode failedResult = LoadJson(failed.Get("params").Items[0].Get("value").AsString);
            Check(failedResult.Get("error_message").AsString == failed.Get("error_message").AsString,
                "failed result error_message channel");
            Check(failedResult.Get("payload").AsString == failed.Get("error_message").AsString,
                "failed result payload channel");

            JsonNode unknownMethod = dispatcher.Dispatch(RequestFrame(instanceId, "not.a.method", null));
            Check(unknownMethod.Get("status").AsString == "error", "unknown method status");
            Check(unknownMethod.Get("error").AsInteger == GcpError.ResultUnknown, "unknown method error code 9");

            JsonNode emojiSchema = LoadJson("{\"type\":\"string\",\"minLength\":1,\"maxLength\":1}");
            Check(GcpSchema.ValidateValue(emojiSchema, JsonNode.String("\uD83D\uDE00"), "v").ErrorCode == 0,
                "surrogate pair counts as one code point");
            Check(GcpSchema.ValidateValue(emojiSchema, JsonNode.String("\uD83D\uDE00\uD83D\uDE00"), "v").ErrorCode != 0,
                "two code points exceed maxLength 1");
            Check(GcpSchema.ValidateValue(LoadJson("{\"type\":\"string\",\"minLength\":2}"),
                JsonNode.String("\uD83D\uDE00"), "v").ErrorCode != 0, "one code point below minLength 2");
            Check(GcpSchema.ValidateValue(LoadJson("{\"type\":\"string\",\"minLength\":2}"),
                JsonNode.String("\uD83D\uDE00a"), "v").ErrorCode == 0, "two code points meet minLength 2");

            JsonNode duplicate;
            string parseError;
            Check(!JsonNode.TryParse("{\"a\":1,\"a\":2}", out duplicate, out parseError) &&
                  parseError.Contains("duplicate"), "duplicate object key rejected");
            Check(!JsonNode.TryParse("{\"a\":{\"b\":1,\"b\":2}}", out duplicate, out parseError),
                "nested duplicate object key rejected");
            Check(JsonNode.TryParse("{\"a\":1,\"b\":2}", out duplicate, out parseError), "unique keys accepted");

            MethodInfo readFrame = typeof(GcpServer).GetMethod("ReadFrame", BindingFlags.NonPublic | BindingFlags.Static);
            foreach (byte lead in new byte[] { 0x80, 0xFF })
            {
                byte[] prefix = { lead, 0x00, 0x00, 0x00 };
                var listener = new TcpListener(IPAddress.Loopback, 0);
                listener.Start();
                try
                {
                    using (var client = new TcpClient())
                    {
                        client.Connect(IPAddress.Loopback, ((IPEndPoint)listener.LocalEndpoint).Port);
                        using (TcpClient accepted = listener.AcceptTcpClient())
                        {
                            NetworkStream clientStream = client.GetStream();
                            clientStream.Write(prefix, 0, prefix.Length);
                            clientStream.Flush();
                            NetworkStream stream = accepted.GetStream();
                            int readCode = GcpServer.ReadFrame(stream, GcpConstants.MaxAuthenticatedFrame,
                                                               GcpClock.Millis() + 2000, out _, out bool oversize);
                            Check(readCode == -1 && oversize, "oversize unsigned frame prefix " + lead.ToString("x2"));
                        }
                    }
                }
                finally { listener.Stop(); }
            }
        }

        private static void SendTestFrame(NetworkStream stream, string text)
        {
            byte[] payload = Encoding.UTF8.GetBytes(text);
            byte[] frame = new byte[payload.Length + 4];
            frame[0] = (byte)((payload.Length >> 24) & 0xFF);
            frame[1] = (byte)((payload.Length >> 16) & 0xFF);
            frame[2] = (byte)((payload.Length >> 8) & 0xFF);
            frame[3] = (byte)(payload.Length & 0xFF);
            Buffer.BlockCopy(payload, 0, frame, 4, payload.Length);
            stream.Write(frame, 0, frame.Length);
            stream.Flush();
        }

        private static void ReadExactTest(NetworkStream stream, byte[] buffer, int count)
        {
            int done = 0;
            while (done < count)
            {
                int read = stream.Read(buffer, done, count - done);
                if (read <= 0) throw new Exception("test frame truncated");
                done += read;
            }
        }

        private static JsonNode ReadTestFrame(NetworkStream stream)
        {
            byte[] prefix = new byte[4];
            ReadExactTest(stream, prefix, 4);
            uint length = ((uint)prefix[0] << 24) | ((uint)prefix[1] << 16) |
                          ((uint)prefix[2] << 8) | prefix[3];
            Check(length > 0 && length <= GcpConstants.MaxAuthenticatedFrame, "test frame length");
            byte[] payload = new byte[(int)length];
            ReadExactTest(stream, payload, (int)length);
            return LoadJson(Encoding.UTF8.GetString(payload));
        }

        private static void VerifyBackpressure(string instanceId)
        {
            string catalogError;
            CatalogSpec catalog = GcpCatalog.Parse(StubCatalog(instanceId), instanceId, out catalogError);
            Check(catalog != null, "backpressure catalog: " + catalogError);
            const string token = "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef";
            var server = new GcpServer(new GcpDispatcher(new StubActionHost(catalog)), token, "127.0.0.1", 0);
            server.Start();
            try
            {
                var inFlight = (SemaphoreSlim)typeof(GcpServer)
                    .GetField("inFlight", BindingFlags.NonPublic | BindingFlags.Instance).GetValue(server);
                for (int i = 0; i < GcpConstants.MaxInFlight; ++i)
                    Check(inFlight.Wait(0), "backpressure saturate " + i);
                try
                {
                    using (var client = new TcpClient())
                    {
                        client.Connect("127.0.0.1", server.Port);
                        client.ReceiveTimeout = 4000;
                        client.SendTimeout = 2000;
                        NetworkStream stream = client.GetStream();
                        var auth = JsonNode.Object();
                        auth.Set("v", JsonNode.Integer(GcpConstants.ProtocolVersion));
                        auth.Set("kind", JsonNode.String("auth"));
                        auth.Set("id", JsonNode.String("auth-1"));
                        var authParams = JsonNode.Object();
                        authParams.Set("gda_token", JsonNode.String(token));
                        auth.Set("params", authParams);
                        SendTestFrame(stream, auth.Serialize());
                        Check(ReadTestFrame(stream).Get("status").AsString == "ok", "backpressure auth ok");
                        SendTestFrame(stream, RequestFrame(instanceId, "capabilities.get", null).Serialize());
                        JsonNode response = ReadTestFrame(stream);
                        Check(response.Get("status").AsString == "error", "backpressure status");
                        Check(response.Get("error").AsInteger == GcpError.BackpressureExceeded, "backpressure error code 15");
                    }
                }
                finally
                {
                    for (int i = 0; i < GcpConstants.MaxInFlight; ++i) inFlight.Release();
                }
            }
            finally { server.Stop(); }
        }

        public static void Main(string[] args)
        {
            string root = args.Length > 0 ? args[0] : "tests/contract/fixtures";
            VerifyProtocolFixtures(root);
            VerifyAuthFixtures(root);
            VerifyRequestAndResultFixtures(root);
            VerifyComposition("unity-parity-test");
            VerifyFailureAndParity("unity-parity-test");
            VerifyBackpressure("unity-parity-test");
            Console.WriteLine("unity-parity-ok:" + checks);
        }
    }
}
