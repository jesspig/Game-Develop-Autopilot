using System;
using System.Collections.Generic;
using System.Text;
using System.Threading;
using Gda.UnityBridge.Protocol;
using UnityEditor;
using UnityEngine;
using UnityEngine.SceneManagement;

namespace Gda.UnityBridge.Editor
{
    public sealed class UnityActionHost : IGcpActionHost
    {
        private readonly List<MainThreadWork> mainQueue = new List<MainThreadWork>();
        private readonly object queueLock = new object();
        private readonly string instanceId;
        private readonly CatalogSpec catalog;
        private bool exportInProgress;

        public UnityActionHost(string instanceId)
        {
            this.instanceId = instanceId;
            JsonNode root = BuildCatalog(instanceId);
            string error;
            catalog = GcpCatalog.Parse(root, instanceId, out error);
            if (catalog == null) throw new InvalidOperationException("invalid Unity action catalog: " + error);
        }

        public CatalogSpec Catalog { get { return catalog; } }
        public string InstanceId { get { return instanceId; } }
        public bool ExportInProgress { get { return exportInProgress; } }

        public void Pump()
        {
            while (true)
            {
                MainThreadWork work;
                lock (queueLock)
                {
                    if (mainQueue.Count == 0) return;
                    work = mainQueue[0];
                    mainQueue.RemoveAt(0);
                    if (work.Cancelled) continue;
                }
                try { work.Body(); }
                catch (Exception) { }
            }
        }

        public GcpActionOutcome Execute(ProgramStep step, string dimensionName, JsonNode resolvedArgs, string traceparent)
        {
            if (dimensionName == "editor_log" || dimensionName == "scene") exportInProgress = false;
            GcpActionOutcome outcome = null;
            bool completed = RunOnMainThread(() => { outcome = ExecuteOnMainThread(step, dimensionName, resolvedArgs); });
            if (!completed) return GcpActionOutcome.Fail(GcpError.MainThreadTimeout, "Unity main thread did not process action");
            return outcome ?? GcpActionOutcome.Fail(GcpError.InvalidArguments, "action produced no outcome");
        }

        private bool RunOnMainThread(Action action)
        {
            using (var done = new ManualResetEventSlim(false))
            {
                var work = new MainThreadWork(null);
                work.Body = () =>
                {
                    if (work.Cancelled) return;
                    try { action(); }
                    finally { done.Set(); }
                };
                lock (queueLock) mainQueue.Add(work);
                if (done.Wait(GcpConstants.HandshakeTimeoutMs)) return true;
                lock (queueLock)
                {
                    work.Cancelled = true;
                    mainQueue.Remove(work);
                }
                return false;
            }
        }

        private sealed class MainThreadWork
        {
            public Action Body;
            public bool Cancelled;

            public MainThreadWork(Action body) { Body = body; }
        }

        private static GcpActionOutcome ExecuteOnMainThread(ProgramStep step, string dimensionName, JsonNode args)
        {
            switch (step.Action)
            {
                case "GameObjectRead": return ReadGameObject(step.Target, args);
                case "GameObjectWrite": return WriteGameObject(step.Target, args);
                case "ComponentInspect": return InspectComponent(step.Target, args);
                case "SceneQuery": return QueryScene();
                case "SceneCreateObject": return CreateObject(args);
                case "AssetQuery": return QueryAsset(step.Target);
                case "EditorLogQuery": return QueryEditorLog(args);
                default: return GcpActionOutcome.Fail(GcpError.UnknownAction, "unknown unity action: " + step.Action);
            }
        }

        private static GameObject FindObject(string target)
        {
            if (string.IsNullOrEmpty(target)) return null;
            Scene scene = SceneManager.GetActiveScene();
            foreach (GameObject root in scene.GetRootGameObjects())
            {
                GameObject found = FindInTree(root.transform, target);
                if (found != null) return found;
            }
            return GameObject.Find(target);
        }

        private static GameObject FindInTree(Transform node, string target)
        {
            if (node.gameObject.name == target || node.name == target) return node.gameObject;
            for (int i = 0; i < node.childCount; ++i)
            {
                GameObject found = FindInTree(node.GetChild(i), target);
                if (found != null) return found;
            }
            return null;
        }

        private static string Handle(GameObject obj)
        {
            return "unity-go-" + obj.GetEntityId().ToString();
        }

        private static GcpActionOutcome ReadGameObject(string target, JsonNode args)
        {
            GameObject obj = FindObject(target);
            if (obj == null) return GcpActionOutcome.Fail(GcpError.ResultUnknown, "GameObject not found: " + target);
            string property = args.Get("property").AsString;
            string value;
            switch (property)
            {
                case "name": value = obj.name; break;
                case "active": value = obj.activeSelf ? "true" : "false"; break;
                case "handle": value = Handle(obj); break;
                default: return GcpActionOutcome.Fail(GcpError.InvalidArguments, "unsupported property");
            }
            var data = JsonNode.Object();
            data.Set("name", JsonNode.String(obj.name));
            data.Set("active", JsonNode.Bool(obj.activeSelf));
            data.Set("handle", JsonNode.String(Handle(obj)));
            data.Set("property", JsonNode.String(property));
            data.Set("value", JsonNode.String(value));
            return GcpActionOutcome.Ok(data);
        }

        private static GcpActionOutcome WriteGameObject(string target, JsonNode args)
        {
            GameObject obj = FindObject(target);
            if (obj == null) return GcpActionOutcome.Fail(GcpError.ResultUnknown, "GameObject not found: " + target);
            string property = args.Get("property").AsString;
            string value = args.Get("value").AsString;
            if (property == "name")
            {
                obj.name = value;
            }
            else if (property == "active")
            {
                bool active;
                if (!bool.TryParse(value, out active))
                    return GcpActionOutcome.Fail(GcpError.InvalidArguments, "active value must be true or false");
                obj.SetActive(active);
            }
            else return GcpActionOutcome.Fail(GcpError.InvalidArguments, "unsupported property");
            EditorUtility.SetDirty(obj);
            var data = JsonNode.Object();
            data.Set("applied", JsonNode.Bool(true));
            data.Set("property", JsonNode.String(property));
            data.Set("value", JsonNode.String(value));
            return GcpActionOutcome.Ok(data);
        }

        private static GcpActionOutcome InspectComponent(string target, JsonNode args)
        {
            GameObject obj = FindObject(target);
            if (obj == null) return GcpActionOutcome.Fail(GcpError.ResultUnknown, "GameObject not found: " + target);
            JsonNode filter = args.Get("component");
            string wanted = filter != null ? filter.AsString : "";
            var names = JsonNode.Array();
            foreach (Component component in obj.GetComponents<Component>())
            {
                if (component == null) continue;
                string name = component.GetType().FullName;
                if (wanted.Length > 0 && name != wanted && component.GetType().Name != wanted) continue;
                names.Add(JsonNode.String(name));
            }
            var data = JsonNode.Object();
            data.Set("target", JsonNode.String(obj.name));
            data.Set("components", names);
            return GcpActionOutcome.Ok(data);
        }

        private static GcpActionOutcome QueryScene()
        {
            Scene scene = SceneManager.GetActiveScene();
            var data = JsonNode.Object();
            data.Set("name", JsonNode.String(scene.name));
            data.Set("path", JsonNode.String(scene.path ?? ""));
            data.Set("root_count", JsonNode.Integer(scene.rootCount));
            return GcpActionOutcome.Ok(data);
        }

        private static GcpActionOutcome CreateObject(JsonNode args)
        {
            string name = args.Get("name").AsString;
            GameObject created = new GameObject(name);
            EditorUtility.SetDirty(created);
            var data = JsonNode.Object();
            data.Set("created", JsonNode.Bool(true));
            data.Set("name", JsonNode.String(created.name));
            data.Set("handle", JsonNode.String(Handle(created)));
            return GcpActionOutcome.Ok(data);
        }

        private static GcpActionOutcome QueryAsset(string target)
        {
            if (string.IsNullOrEmpty(target)) return GcpActionOutcome.Fail(GcpError.InvalidArguments, "asset target is required");
            UnityEngine.Object asset = AssetDatabase.LoadAssetAtPath<UnityEngine.Object>(target);
            var data = JsonNode.Object();
            data.Set("path", JsonNode.String(target));
            data.Set("exists", JsonNode.Bool(asset != null));
            data.Set("type", JsonNode.String(asset != null ? asset.GetType().FullName : ""));
            return GcpActionOutcome.Ok(data);
        }

        private static GcpActionOutcome QueryEditorLog(JsonNode args)
        {
            JsonNode severity = args.Get("severity");
            var data = JsonNode.Object();
            data.Set("unity_version", JsonNode.String(Application.unityVersion));
            data.Set("severity", JsonNode.String(severity != null ? severity.AsString : "info"));
            data.Set("editor_active", JsonNode.Bool(Application.isEditor));
            return GcpActionOutcome.Ok(data);
        }

        private static JsonNode EmptySchema()
        {
            var schema = JsonNode.Object();
            schema.Set("type", JsonNode.String("object"));
            schema.Set("additionalProperties", JsonNode.Bool(false));
            schema.Set("properties", JsonNode.Object());
            return schema;
        }

        private static JsonNode StringProp(string enumValue)
        {
            var prop = JsonNode.Object();
            prop.Set("type", JsonNode.String("string"));
            if (enumValue != null)
            {
                var values = JsonNode.Array();
                foreach (string part in enumValue.Split(',')) values.Add(JsonNode.String(part));
                prop.Set("enum", values);
            }
            return prop;
        }

        private static JsonNode Dimension(string name, string description, bool targetRequired, JsonNode schema, string requiredKeys)
        {
            var dim = JsonNode.Object();
            dim.Set("name", JsonNode.String(name));
            dim.Set("description", JsonNode.String(description));
            dim.Set("target_required", JsonNode.Bool(targetRequired));
            var properties = JsonNode.Object();
            if (schema != null)
            {
                foreach (var pair in schema.Get("properties").Members) properties.Set(pair.Key, pair.Value);
            }
            var body = JsonNode.Object();
            body.Set("type", JsonNode.String("object"));
            body.Set("additionalProperties", JsonNode.Bool(false));
            body.Set("properties", properties);
            if (requiredKeys != null)
            {
                var req = JsonNode.Array();
                foreach (string key in requiredKeys.Split(',')) req.Add(JsonNode.String(key));
                body.Set("required", req);
            }
            dim.Set("input_schema", body);
            return dim;
        }

        private static JsonNode Action(string name, string description, bool readOnly, string confirmation, JsonNode dim)
        {
            var action = JsonNode.Object();
            action.Set("name", JsonNode.String(name));
            action.Set("description", JsonNode.String(description));
            action.Set("read_only", JsonNode.Bool(readOnly));
            if (confirmation != null) action.Set("confirmation", JsonNode.String(confirmation));
            var dims = JsonNode.Array();
            dims.Add(dim);
            action.Set("dimensions", dims);
            action.Set("input_schema", EmptySchema());
            return action;
        }

        private static JsonNode BuildCatalog(string instanceId)
        {
            var root = JsonNode.Object();
            root.Set("surface", JsonNode.String("actions"));
            root.Set("protocol_version", JsonNode.Integer(GcpConstants.ProtocolVersion));
            root.Set("instance_id", JsonNode.String(instanceId));
            root.Set("backend", JsonNode.String("unity"));
            root.Set("backend_version", JsonNode.String(Application.unityVersion));
            root.Set("confirmation_default", JsonNode.String("optional"));
            var sensitive = JsonNode.Array();
            sensitive.Add(JsonNode.String("asset"));
            sensitive.Add(JsonNode.String("editor_script"));
            root.Set("sensitive_dimensions", sensitive);

            var readProps = JsonNode.Object();
            readProps.Set("property", StringProp("name,active,handle"));
            var readSchema = JsonNode.Object();
            readSchema.Set("properties", readProps);
            var writeProps = JsonNode.Object();
            writeProps.Set("property", StringProp("name,active"));
            writeProps.Set("value", StringProp(null));
            var writeSchema = JsonNode.Object();
            writeSchema.Set("properties", writeProps);
            var compProps = JsonNode.Object();
            compProps.Set("component", StringProp(null));
            var compSchema = JsonNode.Object();
            compSchema.Set("properties", compProps);
            var createProps = JsonNode.Object();
            var nameProp = StringProp(null);
            nameProp.Set("minLength", JsonNode.Integer(1));
            nameProp.Set("maxLength", JsonNode.Integer(64));
            createProps.Set("name", nameProp);
            var createSchema = JsonNode.Object();
            createSchema.Set("properties", createProps);
            var logProps = JsonNode.Object();
            logProps.Set("severity", StringProp("info,warning,error"));
            var logSchema = JsonNode.Object();
            logSchema.Set("properties", logProps);

            var actions = JsonNode.Array();
            actions.Add(Action("GameObjectRead", "Read a GameObject property in the active scene", true, null,
                Dimension("game_object", "GameObject hierarchy path or name", true, readSchema, "property")));
            actions.Add(Action("GameObjectWrite", "Modify a GameObject property in the active scene", false, "required",
                Dimension("game_object", "GameObject hierarchy path or name", true, writeSchema, "property,value")));
            actions.Add(Action("ComponentInspect", "Inspect components attached to a GameObject", true, null,
                Dimension("component", "GameObject hierarchy path or name", true, compSchema, null)));
            actions.Add(Action("SceneQuery", "Query the active Unity scene", true, null,
                Dimension("scene", "Active editor scene", false, null, null)));
            actions.Add(Action("SceneCreateObject", "Create a GameObject in the active scene", false, "required",
                Dimension("scene", "Active editor scene", false, createSchema, "name")));
            actions.Add(Action("AssetQuery", "Query an asset by path", true, null,
                Dimension("asset", "Project asset path", true, null, null)));
            actions.Add(Action("EditorLogQuery", "Query current editor state summary", true, null,
                Dimension("editor_log", "Editor log stream", false, logSchema, null)));
            root.Set("actions", actions);
            var extensions = JsonNode.Object();
            var capabilities = JsonNode.Object();
            capabilities.Set("protocol_version", JsonNode.Integer(GcpConstants.ProtocolVersion));
            var methods = JsonNode.Array();
            foreach (string method in GcpMethods.All) methods.Add(JsonNode.String(method));
            capabilities.Set("methods", methods);
            capabilities.Set("features", JsonNode.Array());
            extensions.Set("capabilities", capabilities);
            root.Set("extensions", extensions);
            return root;
        }
    }
}
