namespace Gda.UnityBridge.Protocol
{
    public static class GcpConfirmation
    {
        public static bool NeedsConfirmation(CatalogSpec catalog, JsonNode action, JsonNode dimension, string dimensionName)
        {
            JsonNode readOnly = action.Get("read_only");
            if (readOnly != null && !readOnly.AsBool) return true;
            if (catalog.SensitiveDimensions.Contains(dimensionName)) return true;
            if (IsRequired(action.Get("confirmation"))) return true;
            if (dimension != null && IsRequired(dimension.Get("confirmation"))) return true;
            return catalog.ConfirmationDefault == "required";
        }

        private static bool IsRequired(JsonNode node)
        {
            return node != null && node.Kind == JsonKind.String && node.AsString == "required";
        }
    }
}
