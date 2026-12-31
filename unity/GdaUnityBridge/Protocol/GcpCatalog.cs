using System;
using System.Collections.Generic;
using System.Text.RegularExpressions;

namespace Gda.UnityBridge.Protocol
{
    public sealed class CatalogSpec
    {
        public JsonNode Root;
        public string InstanceId;
        public string Backend;
        public string ConfirmationDefault;
        public HashSet<string> SensitiveDimensions = new HashSet<string>(StringComparer.Ordinal);
        public Dictionary<string, JsonNode> Actions = new Dictionary<string, JsonNode>(StringComparer.Ordinal);
    }

    public static class GcpCatalog
    {
        private static readonly Regex Identifier = new Regex("^[A-Za-z][A-Za-z0-9_.-]*$", RegexOptions.CultureInvariant);
        private static readonly HashSet<string> RootKeys = new HashSet<string>(StringComparer.Ordinal)
        {
            "surface", "protocol_version", "instance_id", "backend", "backend_version",
            "confirmation_default", "sensitive_dimensions", "actions", "extensions"
        };
        private static readonly HashSet<string> ActionKeys = new HashSet<string>(StringComparer.Ordinal)
        {
            "name", "description", "read_only", "confirmation", "dimensions",
            "default_dimension", "input_schema", "result_schema"
        };
        private static readonly HashSet<string> DimensionKeys = new HashSet<string>(StringComparer.Ordinal)
        {
            "name", "description", "target_required", "confirmation", "input_schema"
        };

        public static CatalogSpec Parse(JsonNode root, string expectedInstanceId, out string error)
        {
            error = "";
            var spec = new CatalogSpec();
            if (root == null || root.Kind != JsonKind.Object)
            {
                error = "catalog must be an object";
                return null;
            }
            foreach (var pair in root.Members)
                if (!RootKeys.Contains(pair.Key))
                {
                    error = "disallowed catalog field: " + pair.Key;
                    return null;
                }
            foreach (string forbidden in new[] { "verbs", "dimensions", "object_model", "translation_map" })
                if (root.Has(forbidden))
                {
                    error = "forbidden catalog field: " + forbidden;
                    return null;
                }
            JsonNode surface = root.Get("surface");
            JsonNode version = root.Get("protocol_version");
            JsonNode instance = root.Get("instance_id");
            JsonNode backend = root.Get("backend");
            JsonNode defaultConf = root.Get("confirmation_default");
            JsonNode sensitive = root.Get("sensitive_dimensions");
            JsonNode actions = root.Get("actions");
            if (surface == null || surface.Kind != JsonKind.String || surface.AsString != "actions") { error = "invalid catalog surface"; return null; }
            if (version == null || version.Kind != JsonKind.Integer || version.AsInteger != GcpConstants.ProtocolVersion) { error = "invalid catalog protocol_version"; return null; }
            if (instance == null || instance.Kind != JsonKind.String || instance.AsString.Length == 0) { error = "invalid catalog instance_id"; return null; }
            if (!string.IsNullOrEmpty(expectedInstanceId) && instance.AsString != expectedInstanceId) { error = "catalog instance_id generation mismatch"; return null; }
            if (backend == null || backend.Kind != JsonKind.String || backend.AsString.Length == 0 || backend.AsString.Length > 64) { error = "invalid catalog backend"; return null; }
            if (defaultConf == null || defaultConf.Kind != JsonKind.String || (defaultConf.AsString != "required" && defaultConf.AsString != "optional")) { error = "invalid confirmation_default"; return null; }
            JsonNode backendVersion = root.Get("backend_version");
            if (backendVersion != null && (backendVersion.Kind != JsonKind.String || backendVersion.AsString.Length > 64)) { error = "invalid backend_version"; return null; }
            JsonNode extensions = root.Get("extensions");
            if (extensions != null && extensions.Kind != JsonKind.Object) { error = "invalid extensions"; return null; }
            if (sensitive == null || sensitive.Kind != JsonKind.Array) { error = "invalid sensitive_dimensions"; return null; }
            foreach (JsonNode dim in sensitive.Items)
                if (dim.Kind != JsonKind.String || dim.AsString.Length == 0) { error = "invalid sensitive dimension"; return null; }
            if (actions == null || actions.Kind != JsonKind.Array || actions.Items.Count == 0) { error = "catalog actions must be non-empty"; return null; }

            spec.Root = root;
            spec.InstanceId = instance.AsString;
            spec.Backend = backend.AsString;
            spec.ConfirmationDefault = defaultConf.AsString;
            foreach (JsonNode dim in sensitive.Items) spec.SensitiveDimensions.Add(dim.AsString);

            foreach (JsonNode action in actions.Items)
            {
                if (action.Kind != JsonKind.Object) { error = "action must be an object"; return null; }
                foreach (var pair in action.Members)
                    if (!ActionKeys.Contains(pair.Key)) { error = "disallowed action field: " + pair.Key; return null; }
                JsonNode name = action.Get("name");
                JsonNode desc = action.Get("description");
                JsonNode readOnly = action.Get("read_only");
                JsonNode conf = action.Get("confirmation");
                JsonNode dims = action.Get("dimensions");
                JsonNode defaultDim = action.Get("default_dimension");
                JsonNode inputSchema = action.Get("input_schema");
                JsonNode resultSchema = action.Get("result_schema");
                if (!IsIdentifier(name) || spec.Actions.ContainsKey(name.AsString)) { error = "invalid or duplicate action name"; return null; }
                if (!IsDescription(desc)) { error = "invalid action description"; return null; }
                if (readOnly == null || readOnly.Kind != JsonKind.Bool) { error = "invalid read_only"; return null; }
                if (conf != null && !IsConfirmation(conf)) { error = "invalid action confirmation"; return null; }
                if (!IsObjectSchema(inputSchema)) { error = "invalid action input_schema"; return null; }
                SchemaResult schemaCheck = GcpSchema.ValidateSchema(inputSchema, "actions." + name.AsString + ".input_schema");
                if (schemaCheck.ErrorCode != 0) { error = schemaCheck.Message; return null; }
                if (resultSchema != null)
                {
                    schemaCheck = GcpSchema.ValidateSchema(resultSchema, "actions." + name.AsString + ".result_schema");
                    if (schemaCheck.ErrorCode != 0) { error = schemaCheck.Message; return null; }
                }
                if (dims == null || dims.Kind != JsonKind.Array || dims.Items.Count == 0) { error = "action dimensions must be non-empty"; return null; }
                var dimNames = new HashSet<string>(StringComparer.Ordinal);
                foreach (JsonNode dim in dims.Items)
                {
                    if (dim.Kind != JsonKind.Object) { error = "dimension must be an object"; return null; }
                    foreach (var pair in dim.Members)
                        if (!DimensionKeys.Contains(pair.Key)) { error = "disallowed dimension field: " + pair.Key; return null; }
                    JsonNode dimName = dim.Get("name");
                    JsonNode dimDesc = dim.Get("description");
                    JsonNode required = dim.Get("target_required");
                    JsonNode dimConf = dim.Get("confirmation");
                    JsonNode dimSchema = dim.Get("input_schema");
                    if (!IsIdentifier(dimName) || !dimNames.Add(dimName.AsString)) { error = "invalid or duplicate dimension name"; return null; }
                    if (!IsDescription(dimDesc)) { error = "invalid dimension description"; return null; }
                    if (required == null || required.Kind != JsonKind.Bool) { error = "invalid target_required"; return null; }
                    if (dimConf != null && !IsConfirmation(dimConf)) { error = "invalid dimension confirmation"; return null; }
                    if (!IsObjectSchema(dimSchema)) { error = "invalid dimension input_schema"; return null; }
                    schemaCheck = GcpSchema.ValidateSchema(dimSchema, "dimensions." + dimName.AsString);
                    if (schemaCheck.ErrorCode != 0) { error = schemaCheck.Message; return null; }
                }
                if (defaultDim != null && (defaultDim.Kind != JsonKind.String || !dimNames.Contains(defaultDim.AsString)))
                {
                    error = "default_dimension not declared";
                    return null;
                }
                spec.Actions.Add(name.AsString, action);
            }
            return spec;
        }

        public static int Bind(CatalogSpec catalog, string backend, string actionName,
                               out string dimensionName, out JsonNode dimension, out JsonNode mergedSchema,
                               out string message)
        {
            dimensionName = "";
            dimension = null;
            mergedSchema = null;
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
            JsonNode dims = action.Get("dimensions");
            JsonNode defaultDim = action.Get("default_dimension");
            JsonNode chosen = null;
            if (defaultDim != null && defaultDim.Kind == JsonKind.String)
            {
                foreach (JsonNode candidate in dims.Items)
                    if (candidate.Get("name").AsString == defaultDim.AsString) { chosen = candidate; break; }
            }
            else if (dims.Items.Count == 1)
            {
                chosen = dims.Items[0];
            }
            if (chosen == null)
            {
                message = "dimension is required for action " + actionName;
                return GcpError.UnknownDimension;
            }
            dimensionName = chosen.Get("name").AsString;
            dimension = chosen;
            mergedSchema = GcpSchema.Merge(action.Get("input_schema"), chosen.Get("input_schema"));
            if (mergedSchema == null)
            {
                message = "action and dimension input_schema conflict";
                return GcpError.InvalidArguments;
            }
            return GcpError.None;
        }

        public static int BindDimension(CatalogSpec catalog, JsonNode action, string dimensionName,
                                        out JsonNode dimension, out JsonNode mergedSchema, out string message)
        {
            dimension = null;
            mergedSchema = null;
            message = "";
            JsonNode dims = action.Get("dimensions");
            foreach (JsonNode candidate in dims.Items)
            {
                if (candidate.Get("name").AsString != dimensionName) continue;
                dimension = candidate;
                break;
            }
            if (dimension == null)
            {
                message = "unknown dimension: " + dimensionName;
                return GcpError.UnknownDimension;
            }
            mergedSchema = GcpSchema.Merge(action.Get("input_schema"), dimension.Get("input_schema"));
            if (mergedSchema == null)
            {
                message = "action and dimension input_schema conflict";
                return GcpError.InvalidArguments;
            }
            return GcpError.None;
        }

        private static bool IsIdentifier(JsonNode node)
        {
            return node != null && node.Kind == JsonKind.String && node.AsString.Length >= 1 &&
                   node.AsString.Length <= 64 && Identifier.IsMatch(node.AsString);
        }

        private static bool IsDescription(JsonNode node)
        {
            return node != null && node.Kind == JsonKind.String && node.AsString.Length >= 1 && node.AsString.Length <= 512;
        }

        private static bool IsConfirmation(JsonNode node)
        {
            return node.Kind == JsonKind.String && (node.AsString == "required" || node.AsString == "optional");
        }

        private static bool IsObjectSchema(JsonNode node)
        {
            if (node == null || node.Kind != JsonKind.Object) return false;
            JsonNode type = node.Get("type");
            JsonNode additional = node.Get("additionalProperties");
            return type != null && type.Kind == JsonKind.String && type.AsString == "object" &&
                   additional != null && additional.Kind == JsonKind.Bool && !additional.AsBool;
        }
    }
}
