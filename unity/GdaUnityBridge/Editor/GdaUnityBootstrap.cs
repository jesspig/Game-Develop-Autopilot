using System;
using System.Diagnostics;
using System.Globalization;
using System.IO;
using System.Security.Cryptography;
using System.Text;
using Gda.UnityBridge.Protocol;
using UnityEditor;
using UnityEngine;

namespace Gda.UnityBridge.Editor
{
    [InitializeOnLoad]
    public static class GdaUnityBootstrap
    {
        private static GcpServer server;
        private static UnityActionHost host;
        private static string registrationPath;

        static GdaUnityBootstrap()
        {
            EditorApplication.update -= OnUpdate;
            EditorApplication.update += OnUpdate;
            AppDomain.CurrentDomain.DomainUnload -= OnDomainUnload;
            AppDomain.CurrentDomain.DomainUnload += OnDomainUnload;
            Start();
        }

        public static void Start()
        {
            Stop();
            if (IsAssetImportWorker()) return;
            if (Environment.GetEnvironmentVariable("GDA_PORT") != null ||
                Environment.GetEnvironmentVariable("GDA_HOST") != null)
            {
                UnityEngine.Debug.LogWarning("[gda-unity] GDA_PORT/GDA_HOST are not supported; control plane not started");
                return;
            }
            string projectRoot = Path.GetFullPath(Path.Combine(Application.dataPath, "..")).Replace('\\', '/');
            string instanceId = "unity-" + ProjectHash(projectRoot) + "-" +
                Process.GetCurrentProcess().Id.ToString(CultureInfo.InvariantCulture) + "-" + GcpClockMillis().ToString(CultureInfo.InvariantCulture);
            host = new UnityActionHost(instanceId);
            var dispatcher = new GcpDispatcher(host);
            string token = GcpToken.Generate();
            server = new GcpServer(dispatcher, token, "127.0.0.1", 0);
            server.Start();
            ClearOldRegistrations(instancesDirectory(projectRoot), "unity-" + ProjectHash(projectRoot) + "-", instanceId + ".json");
            WriteRegistration(projectRoot, instanceId, token, server.Port);
        }

        public static void Stop()
        {
            if (server != null)
            {
                server.Stop();
                server = null;
            }
            if (!string.IsNullOrEmpty(registrationPath))
            {
                try { if (File.Exists(registrationPath)) File.Delete(registrationPath); } catch (Exception) { }
                registrationPath = null;
            }
            host = null;
        }

        private static void OnUpdate()
        {
            if (host != null) host.Pump();
        }

        private static void OnDomainUnload(object sender, EventArgs e)
        {
            Stop();
        }

        private static bool IsAssetImportWorker()
        {
            string[] args = Environment.GetCommandLineArgs();
            foreach (string arg in args)
                if (arg == "-parentPid" || arg == "-adb2") return true;
            return false;
        }

        private static string instancesDirectory(string projectRoot)
        {
            return (projectRoot + "/.gda/instances").Replace('\\', '/');
        }

        private static void ClearOldRegistrations(string instancesDir, string prefix, string currentFile)
        {
            if (!Directory.Exists(instancesDir)) return;
            foreach (string file in Directory.GetFiles(instancesDir, "*.json"))
            {
                string name = Path.GetFileName(file);
                if (name == currentFile || !name.StartsWith(prefix, StringComparison.Ordinal)) continue;
                try { File.Delete(file); } catch (Exception) { }
            }
        }

        private static void WriteRegistration(string projectRoot, string instanceId, string token, int port)
        {
            string gdaHome = (projectRoot + "/.gda").Replace('\\', '/');
            string instancesDir = instancesDirectory(projectRoot);
            Directory.CreateDirectory(instancesDir);
            registrationPath = Path.Combine(instancesDir, instanceId + ".json");
            long createdAt = GcpClockMillis();
            int pid = Process.GetCurrentProcess().Id;
            var ipc = JsonNode.Object();
            ipc.Set("auth", JsonNode.String("token"));
            ipc.Set("created_at", JsonNode.Integer(createdAt));
            ipc.Set("framing", JsonNode.String("length-prefixed-json"));
            ipc.Set("host", JsonNode.String("127.0.0.1"));
            ipc.Set("kind", JsonNode.String("tcp"));
            ipc.Set("pid", JsonNode.Integer(pid));
            ipc.Set("port", JsonNode.Integer(port));
            ipc.Set("protocol", JsonNode.String("gcp-native"));
            ipc.Set("token", JsonNode.String(token));
            ipc.Set("version", JsonNode.Integer(1));
            var endpoints = JsonNode.Object();
            endpoints.Set("ipc", ipc);
            var record = JsonNode.Object();
            record.Set("backend", JsonNode.String("unity"));
            record.Set("instance_id", JsonNode.String(instanceId));
            record.Set("pid", JsonNode.Integer(pid));
            record.Set("project_path", JsonNode.String(projectRoot));
            record.Set("started_at", JsonNode.Integer(createdAt));
            record.Set("version", JsonNode.String("0.4.4-dev"));
            record.Set("gda_home", JsonNode.String(gdaHome));
            record.Set("endpoints", endpoints);
            File.WriteAllText(registrationPath, record.Serialize() + "\n", new UTF8Encoding(false));
        }

        private static string ProjectHash(string text)
        {
            using (SHA256 sha = SHA256.Create())
            {
                byte[] hash = sha.ComputeHash(Encoding.UTF8.GetBytes(text.ToLowerInvariant()));
                return BitConverter.ToString(hash, 0, 4).Replace("-", "").ToLowerInvariant();
            }
        }

        private static long GcpClockMillis()
        {
            return (long)(Stopwatch.GetTimestamp() * 1000.0 / Stopwatch.Frequency);
        }
    }
}
