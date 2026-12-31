using System;
using System.Collections.Generic;

namespace Gda.UnityBridge.Protocol
{
    public sealed class GcpActionOutcome
    {
        public int ErrorCode;
        public string Message;
        public JsonNode Data;

        public static GcpActionOutcome Ok(JsonNode data)
        {
            return new GcpActionOutcome { ErrorCode = 0, Message = "", Data = data ?? JsonNode.Object() };
        }
        public static GcpActionOutcome Fail(int code, string message)
        {
            return new GcpActionOutcome { ErrorCode = code, Message = message ?? "", Data = null };
        }
    }

    public interface IGcpActionHost
    {
        CatalogSpec Catalog { get; }
        string InstanceId { get; }
        bool ExportInProgress { get; }
        GcpActionOutcome Execute(ProgramStep step, string dimensionName, JsonNode resolvedArgs, string traceparent);
    }

    public sealed class GcpDispatcher
    {
        private readonly IGcpActionHost host;
        private readonly string instanceId;

        public GcpDispatcher(IGcpActionHost actionHost)
        {
            host = actionHost ?? throw new ArgumentNullException(nameof(actionHost));
            instanceId = host.InstanceId;
        }

        public JsonNode Dispatch(JsonNode request)
        {
            string id = request.Get("id") != null ? request.Get("id").AsString : "";
            string method = request.Get("method") != null && request.Get("method").Kind == JsonKind.String
                ? request.Get("method").AsString : "";
            int validation = GcpEnvelope.ValidateRequest(request, instanceId);
            if (validation != 0)
            {
                return Error(id, instanceId, method, validation, "request validation failed (" + validation + ")");
            }
            switch (method)
            {
                case "hello": return Hello(id);
                case "capabilities.get": return Capabilities(id, request);
                case "program.run": return ProgramRun(id, request);
                case "task.list": return Ok(id, method, JsonNode.Array());
                case "task.get": return Error(id, instanceId, method, GcpError.TaskNotFound, "task not found");
                case "task.cancel": return Error(id, instanceId, method, GcpError.TaskNotFound, "task not found");
                case "events.subscribe": return Ok(id, method, EventAck(1));
                case "events.resume": return Error(id, instanceId, method, GcpError.CursorExpired, "cursor expired");
                case "events.unsubscribe": return Ok(id, method, JsonNode.Object());
                case "log.subscribe": return Ok(id, method, JsonNode.Object());
                case "log.unsubscribe": return Ok(id, method, JsonNode.Object());
                case "trace.get": return Ok(id, method, JsonNode.Array());
                default: return Error(id, instanceId, method, GcpError.ResultUnknown, "unknown control method");
            }
        }

        private JsonNode Hello(string id)
        {
            var payload = JsonNode.Object();
            payload.Set("instance_id", JsonNode.String(instanceId));
            var caps = JsonNode.Object();
            caps.Set("protocol_version", JsonNode.Integer(GcpConstants.ProtocolVersion));
            caps.Set("backend", JsonNode.String(host.Catalog.Backend));
            var methods = JsonNode.Array();
            foreach (string method in GcpMethods.All) methods.Add(JsonNode.String(method));
            caps.Set("methods", methods);
            payload.Set("capabilities", caps);
            return Ok(id, "hello", payload);
        }

        private JsonNode Capabilities(string id, JsonNode request)
        {
            string versionText = GcpEnvelope.ParamValue(request, "protocol_version");
            if (!string.IsNullOrEmpty(versionText))
            {
                JsonNode versionNode;
                string parseError;
                if (!JsonNode.TryParse(versionText, out versionNode, out parseError) ||
                    versionNode.Kind != JsonKind.Integer || versionNode.AsInteger != GcpConstants.ProtocolVersion)
                    return Error(id, instanceId, "capabilities.get", GcpError.UnsupportedVersion, "unsupported protocol_version");
            }
            string surface = GcpEnvelope.ParamValue(request, "surface");
            if (!string.IsNullOrEmpty(surface) && surface != "actions")
                return Error(id, instanceId, "capabilities.get", GcpError.InvalidArguments, "unsupported surface");
            string backend = GcpEnvelope.ParamValue(request, "backend");
            if (!string.IsNullOrEmpty(backend) && backend != host.Catalog.Backend)
                return Error(id, instanceId, "capabilities.get", GcpError.CapabilityMismatch, "selected instance backend mismatch");
            return GcpEnvelope.Response(id, instanceId, "capabilities.get", "ok", 0, "",
                GcpEnvelope.ResultParams(host.Catalog.Root));
        }

        private JsonNode ProgramRun(string id, JsonNode request)
        {
            JsonNode parameters = request.Get("params");
            if (parameters.Items.Count != 1)
                return Error(id, instanceId, "program.run", GcpError.InvalidArguments, "program.run requires exactly one program param");
            JsonNode key = parameters.Items[0].Get("key");
            if (key == null || key.AsString != "program")
                return Error(id, instanceId, "program.run", GcpError.MissingParameter, "missing program param");
            string programText = GcpEnvelope.ParamValue(request, "program");
            if (string.IsNullOrEmpty(programText))
                return Error(id, instanceId, "program.run", GcpError.MissingParameter, "empty program param");
            ProgramSpec program;
            string error;
            int code = GcpProgram.Parse(programText, out program, out error);
            if (code != 0) return Error(id, instanceId, "program.run", code, error);
            if (program.Backend != host.Catalog.Backend)
                return Error(id, instanceId, "program.run", GcpError.CapabilityMismatch, "program backend mismatch");

            CatalogSpec catalog = host.Catalog;
            var bindings = new List<Binding>();
            for (int i = 0; i < program.Steps.Count; ++i)
            {
                ProgramStep step = program.Steps[i];
                string dimName;
                JsonNode dim;
                JsonNode schema;
                string message;
                code = string.IsNullOrEmpty(step.Dimension)
                    ? GcpCatalog.Bind(catalog, step.Backend, step.Action, out dimName, out dim, out schema, out message)
                    : BindExplicit(catalog, step.Backend, step.Action, step.Dimension, out dim, out schema, out message);
                if (code != 0) return Error(id, instanceId, "program.run", code, "step " + i + ": " + message);
                dimName = string.IsNullOrEmpty(step.Dimension)
                    ? (dim.Get("name").AsString) : step.Dimension;
                if (dim.Get("target_required").AsBool && string.IsNullOrEmpty(step.Target))
                    return Error(id, instanceId, "program.run", GcpError.InvalidArguments, "step " + i + ": target is required for dimension " + dimName);

                JsonNode action = catalog.Actions[step.Action];
                if (GcpConfirmation.NeedsConfirmation(catalog, action, dim, dimName) && !step.Confirm)
                    return Error(id, instanceId, "program.run", GcpError.ConfirmationRequired, "step " + i + ": confirmation required for " + step.Action);
                bindings.Add(new Binding { Action = action, Dimension = dim, DimensionName = dimName, Schema = schema });
            }
            if (host.ExportInProgress)
                return Error(id, instanceId, "program.run", GcpError.ExportInProgress, "export in progress");

            JsonNode trace = request.Get("trace");
            string traceparent = trace != null && trace.Get("traceparent") != null ? trace.Get("traceparent").AsString : "";
            var results = JsonNode.Array();
            var stepData = new Dictionary<string, JsonNode>(StringComparer.Ordinal);
            var memory = new Dictionary<string, string>(StringComparer.Ordinal);
            int completed = 0;
            for (int i = 0; i < program.Steps.Count; ++i)
            {
                ProgramStep step = program.Steps[i];
                Binding binding = bindings[i];
                int resolveError;
                string resolveMessage;
                JsonNode resolved = GcpProgram.ResolveArgs(step.Args, stepData, memory, out resolveError, out resolveMessage, 0);
                if (resolveError != 0)
                    return StepFailure(id, results, completed, i, step, binding, resolveError, resolveMessage, traceparent);
                SchemaResult finalCheck = GcpSchema.ValidateValue(binding.Schema, resolved, "steps[" + i + "].args");
                if (finalCheck.ErrorCode != 0)
                    return StepFailure(id, results, completed, i, step, binding, finalCheck.ErrorCode, finalCheck.Message, traceparent);
                GcpActionOutcome outcome = host.Execute(step, binding.DimensionName, resolved, traceparent);
                if (outcome.ErrorCode != 0)
                    return StepFailure(id, results, completed, i, step, binding, outcome.ErrorCode, outcome.Message, traceparent);
                JsonNode record = StepRecord(i, "ok", step, binding.DimensionName, outcome.Data, 0, "", traceparent, completed + 1);
                results.Add(record);
                if (!string.IsNullOrEmpty(step.As))
                {
                    stepData[step.As] = outcome.Data;
                }
                foreach (var mapping in program.Memory)
                {
                    if (memory.ContainsKey(mapping.Key)) continue;
                    JsonNode prior;
                    if (!stepData.TryGetValue(mapping.Value, out prior)) continue;
                    JsonNode priorHandle = prior.Get("handle");
                    if (priorHandle == null || priorHandle.Kind != JsonKind.String)
                        return Error(id, instanceId, "program.run", GcpError.InvalidArguments, "memory source has no string handle: " + mapping.Value);
                    memory[mapping.Key] = priorHandle.AsString;
                }
                ++completed;
            }
            foreach (var mapping in program.Memory)
                if (!memory.ContainsKey(mapping.Key))
                    return Error(id, instanceId, "program.run", GcpError.ResultUnknown, "memory source not found: " + mapping.Value);
            JsonNode result = GcpEnvelope.Result("ok", results.Serialize(), 0, "", id, "");
            return GcpEnvelope.Response(id, instanceId, "program.run", "ok", 0, "", GcpEnvelope.ResultParams(result));
        }

        private JsonNode StepFailure(string id, JsonNode results, int completed, int index,
                                     ProgramStep step, Binding binding, int code, string message,
                                     string traceparent)
        {
            results.Add(StepRecord(index, "error", step, binding.DimensionName, null, code, message,
                                   traceparent, completed));
            string payload = results.Serialize();
            return ErrorWithPayload(id, "program.run", code, payload, payload);
        }

        private static JsonNode StepRecord(int index, string status, ProgramStep step, string dimensionName,
                                           JsonNode data, int errorCode, string errorMessage, string traceparent,
                                           int completedSteps)
        {
            var obj = JsonNode.Object();
            obj.Set("status", JsonNode.String(status));
            obj.Set("step_index", JsonNode.Integer(index));
            obj.Set("backend", JsonNode.String(step.Backend ?? ""));
            obj.Set("action", JsonNode.String(step.Action));
            obj.Set("dimension", JsonNode.String(dimensionName));
            if (!string.IsNullOrEmpty(step.As)) obj.Set("as", JsonNode.String(step.As));
            if (data != null) obj.Set("data", data);
            if (errorCode != 0) obj.Set("error_code", JsonNode.Integer(errorCode));
            if (!string.IsNullOrEmpty(errorMessage)) obj.Set("error_message", JsonNode.String(errorMessage));
            var trace = JsonNode.Object();
            trace.Set("traceparent", JsonNode.String(traceparent));
            obj.Set("trace", trace);
            obj.Set("completed_steps", JsonNode.Integer(completedSteps));
            return obj;
        }

        private static int BindExplicit(CatalogSpec catalog, string backend, string actionName, string dimensionName,
                                        out JsonNode dimension, out JsonNode schema, out string message)
        {
            dimension = null;
            schema = null;
            message = "";
            if (!string.IsNullOrEmpty(backend) && backend != catalog.Backend)
            {
                message = "selected instance backend mismatch";
                return GcpError.CapabilityMismatch;
            }
            JsonNode action;
            if (actionName == null || !catalog.Actions.TryGetValue(actionName, out action))
            {
                message = "unknown action: " + (actionName ?? "");
                return GcpError.UnknownAction;
            }
            return GcpCatalog.BindDimension(catalog, action, dimensionName, out dimension, out schema, out message);
        }

        private static JsonNode EventAck(long seq)
        {
            var ack = JsonNode.Object();
            ack.Set("seq", JsonNode.Integer(seq));
            ack.Set("event_type", JsonNode.String("ack"));
            return ack;
        }

        private JsonNode Ok(string id, string method, JsonNode payload)
        {
            JsonNode result = GcpEnvelope.Result("ok", payload.Serialize(), 0, "", id, "");
            return GcpEnvelope.Response(id, instanceId, method, "ok", 0, "", GcpEnvelope.ResultParams(result));
        }

        private JsonNode Error(string id, string instance, string method, int code, string message)
        {
            return GcpEnvelope.Response(id, instance, method, "error", code, message, null);
        }

        private JsonNode ErrorWithPayload(string id, string method, int code, string message, string payload)
        {
            JsonNode result = GcpEnvelope.Result("error", payload, code, message, id, "");
            return GcpEnvelope.Response(id, instanceId, method, "error", code, message, GcpEnvelope.ResultParams(result));
        }

        private sealed class Binding
        {
            public JsonNode Action;
            public JsonNode Dimension;
            public string DimensionName;
            public JsonNode Schema;
        }
    }
}
