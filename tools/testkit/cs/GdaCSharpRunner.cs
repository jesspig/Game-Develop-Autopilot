using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Reflection;
using Godot;

namespace Gda.TestKit
{
    [GlobalClass]
    public partial class GdaCSharpRunner : Node
    {
        private static string Escape(string value)
        {
            if (value == null) return "";
            var result = new System.Text.StringBuilder(value.Length);
            foreach (char c in value)
            {
                if (c == '\\') result.Append("\\\\");
                else if (c == '"') result.Append("\\\"");
                else if (c == '\n') result.Append("\\n");
                else if (c == '\r') result.Append("\\r");
                else if (c < 0x20) result.Append("\\u").Append(((int)c).ToString("x4"));
                else result.Append(c);
            }
            return result.ToString();
        }

        private static string ResultLine(string id, string status, string reason, string trace, long durationMs)
        {
            return "{\"id\":\"" + Escape(id) + "\",\"status\":\"" + Escape(status) + "\",\"reason\":\"" +
                   Escape(reason) + "\",\"stack\":\"" + Escape(trace) + "\",\"duration_ms\":" + durationMs + "}";
        }

        private static MethodInfo[] FindHooks(Type type, string attributeName)
        {
            return type.GetMethods(BindingFlags.Public | BindingFlags.Instance)
                .Where(m => m.GetCustomAttributes().Any(a => a.GetType().Name == attributeName))
                .ToArray();
        }

        public void RunCases(string casesFile, string resultFile)
        {
            var lines = new List<string>();
            if (!File.Exists(casesFile))
            {
                File.WriteAllText(resultFile, "{\"id\":\"runner\",\"status\":\"error\",\"reason\":\"missing cases file\"}\n");
                return;
            }
            foreach (var raw in File.ReadAllLines(casesFile))
            {
                if (string.IsNullOrWhiteSpace(raw)) continue;
                var parts = raw.Split('|');
                if (parts.Length < 3) continue;
                string scriptPath = parts[0];
                string methodName = parts[1];
                string caseId = parts[2];
                var start = DateTime.UtcNow;
                GdaAssert.Reset();
                try
                {
                    string typeName = Path.GetFileNameWithoutExtension(scriptPath);
                    var type = Assembly.GetExecutingAssembly().GetTypes()
                        .FirstOrDefault(t => t.Name == typeName && typeof(Node).IsAssignableFrom(t));
                    if (type == null)
                    {
                        lines.Add(ResultLine(caseId, "skipped",
                            "C# type not compiled or class name does not match filename: " + typeName, "", 0));
                        continue;
                    }
                    var instance = Activator.CreateInstance(type) as Node;
                    if (instance == null)
                    {
                        lines.Add(ResultLine(caseId, "error", "cannot instantiate C# type: " + typeName, "", 0));
                        continue;
                    }
                    var testCase = instance as GdaTestCase;
                    var method = type.GetMethod(methodName, BindingFlags.Public | BindingFlags.Instance);
                    if (method == null)
                    {
                        lines.Add(ResultLine(caseId, "error", "missing method: " + methodName, "", 0));
                        instance.Free();
                        continue;
                    }
                    if (testCase != null && !string.IsNullOrEmpty(testCase.SkippedReason))
                    {
                        lines.Add(ResultLine(caseId, "skipped", testCase.SkippedReason, "", 0));
                        instance.Free();
                        continue;
                    }
                    foreach (var hook in FindHooks(type, "BeforeAllAttribute")) hook.Invoke(instance, null);
                    testCase?.BeforeAll();
                    foreach (var hook in FindHooks(type, "BeforeEachAttribute")) hook.Invoke(instance, null);
                    testCase?.BeforeEach();
                    if (!GdaAssert.Fatal)
                    {
                        method.Invoke(instance, null);
                    }
                    if (testCase != null && !string.IsNullOrEmpty(testCase.SkippedReason))
                    {
                        lines.Add(ResultLine(caseId, "skipped", testCase.SkippedReason, "",
                            (long)(DateTime.UtcNow - start).TotalMilliseconds));
                        testCase.AfterEach();
                        testCase.AssertNoLeaks();
                        foreach (var hook in FindHooks(type, "AfterEachAttribute")) hook.Invoke(instance, null);
                        testCase.AfterAll();
                        foreach (var hook in FindHooks(type, "AfterAllAttribute")) hook.Invoke(instance, null);
                        testCase.Cleanup();
                        instance.Free();
                        continue;
                    }
                    testCase?.AfterEach();
                    testCase?.AssertNoLeaks();
                    foreach (var hook in FindHooks(type, "AfterEachAttribute")) hook.Invoke(instance, null);
                    testCase?.AfterAll();
                    foreach (var hook in FindHooks(type, "AfterAllAttribute")) hook.Invoke(instance, null);
                    testCase?.Cleanup();
                    var failures = GdaAssert.Failures.ToList();
                    if (failures.Count > 0)
                    {
                        lines.Add(ResultLine(caseId, "failed",
                            string.Join("; ", failures.Select(f => f.Kind + ": " + f.Message)), "",
                            (long)(DateTime.UtcNow - start).TotalMilliseconds));
                    }
                    else
                    {
                        lines.Add(ResultLine(caseId, "passed", "", "", (long)(DateTime.UtcNow - start).TotalMilliseconds));
                    }
                    instance.Free();
                }
                catch (Exception ex)
                {
                    var inner = ex is TargetInvocationException tie && tie.InnerException != null ? tie.InnerException : ex;
                    string status = inner is GdaAssertionFailure ? "failed" : "error";
                    lines.Add(ResultLine(caseId, status, inner.Message, inner.StackTrace ?? "",
                        (long)(DateTime.UtcNow - start).TotalMilliseconds));
                }
            }
            File.WriteAllText(resultFile, string.Join("\n", lines) + (lines.Count > 0 ? "\n" : ""));
        }
    }
}
