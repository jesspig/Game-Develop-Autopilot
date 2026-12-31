import { describe, expect, test } from "bun:test";
import fs from "node:fs";
import os from "node:os";
import path from "node:path";

const ROOT = path.resolve(import.meta.dir, "..");
const UNITY_DIR = path.join(ROOT, "unity/GdaUnityBridge");
const STUBS = `using System;

namespace UnityEngine
{
  public class Object
  {
    public string name = "";
  }
  public class Component : Object
  {
    public GameObject gameObject;
  }
  public class Transform : Component
  {
    public int childCount { get { return 0; } }
    public Transform GetChild(int index) { return null; }
  }
  public class GameObject : Object
  {
    public Transform transform;
    public bool activeSelf = true;
    public GameObject()
    {
      transform = new Transform();
      transform.gameObject = this;
    }
    public GameObject(string name) : this() { this.name = name; }
    public void SetActive(bool value) { activeSelf = value; }
    public long GetEntityId() { return 1; }
    public T[] GetComponents<T>() where T : class { return Array.Empty<T>(); }
    public static GameObject Find(string name) { return null; }
  }
  public static class Application
  {
    public static string unityVersion = "2022.3.0f1";
    public static bool isEditor = true;
  }
}

namespace UnityEngine.SceneManagement
{
  public class Scene
  {
    public string name = "TestScene";
    public string path = "";
    public int rootCount = 0;
    public UnityEngine.GameObject[] GetRootGameObjects() { return Array.Empty<UnityEngine.GameObject>(); }
  }
  public static class SceneManager
  {
    public static Scene GetActiveScene() { return new Scene(); }
  }
}

namespace UnityEditor
{
  public static class EditorUtility
  {
    public static void SetDirty(UnityEngine.Object target) { }
  }
  public static class AssetDatabase
  {
    public static T LoadAssetAtPath<T>(string assetPath) where T : UnityEngine.Object { return null; }
  }
}
`;

const PROBE = `using System;
using System.Collections;
using System.Reflection;
using System.Threading;
using Gda.UnityBridge.Editor;

public static class UnityActionHostProbe
{
  private const BindingFlags Flags = BindingFlags.Instance | BindingFlags.NonPublic | BindingFlags.Public;

  private static object InvokeRunOnMainThread(UnityActionHost host, Action action)
  {
    MethodInfo method = typeof(UnityActionHost).GetMethod("RunOnMainThread", Flags);
    if (method == null) throw new InvalidOperationException("RunOnMainThread not found");
    return method.Invoke(host, new object[] { action });
  }

  private static int QueueCount(UnityActionHost host)
  {
    FieldInfo field = typeof(UnityActionHost).GetField("mainQueue", Flags);
    if (field == null) throw new InvalidOperationException("mainQueue not found");
    IList queue = field.GetValue(host) as IList;
    if (queue == null) throw new InvalidOperationException("mainQueue is not IList");
    return queue.Count;
  }

  public static int Main()
  {
    var host = new UnityActionHost("unity-probe");
    int failures = 0;

    int timedOutExecutions = 0;
    using (var executed = new ManualResetEventSlim(false))
    {
      bool? timeoutResult = null;
      var worker = new Thread(() =>
      {
        timeoutResult = (bool)InvokeRunOnMainThread(host, () =>
        {
          Interlocked.Increment(ref timedOutExecutions);
          executed.Set();
        });
      });
      worker.IsBackground = true;
      worker.Start();
      if (!worker.Join(6000))
      {
        Console.WriteLine("UnityActionHostProbe RunOnMainThread did not time out");
        return 1;
      }
      if (timeoutResult != false)
      {
        Console.WriteLine("UnityActionHostProbe expected false on timeout, got " + timeoutResult);
        failures++;
      }
      host.Pump();
      if (timedOutExecutions != 0)
      {
        Console.WriteLine("UnityActionHostProbe cancelled work executed: " + timedOutExecutions);
        failures++;
      }
      int count = QueueCount(host);
      if (count != 0)
      {
        Console.WriteLine("UnityActionHostProbe queue not empty after timeout: " + count);
        failures++;
      }
    }

    int normalExecutions = 0;
    using (var executed = new ManualResetEventSlim(false))
    {
      bool? normalResult = null;
      var worker = new Thread(() =>
      {
        normalResult = (bool)InvokeRunOnMainThread(host, () =>
        {
          Interlocked.Increment(ref normalExecutions);
          executed.Set();
        });
      });
      worker.IsBackground = true;
      worker.Start();
      for (int i = 0; i < 200 && !executed.IsSet; i++)
      {
        host.Pump();
        if (!executed.IsSet) Thread.Sleep(10);
      }
      if (!worker.Join(6000))
      {
        Console.WriteLine("UnityActionHostProbe normal path did not finish");
        return 1;
      }
      if (normalResult != true)
      {
        Console.WriteLine("UnityActionHostProbe expected true on normal path, got " + normalResult);
        failures++;
      }
      if (normalExecutions != 1)
      {
        Console.WriteLine("UnityActionHostProbe expected 1 execution, got " + normalExecutions);
        failures++;
      }
      int count = QueueCount(host);
      if (count != 0)
      {
        Console.WriteLine("UnityActionHostProbe queue not empty after normal path: " + count);
        failures++;
      }
    }

    Console.WriteLine("UnityActionHostProbe failures=" + failures);
    return failures == 0 ? 0 : 1;
  }
}
`;

describe("UnityActionHost main thread timeout cancellation", () => {
  test("cancels and removes timed-out work while preserving normal Pump execution", () => {
    const dir = fs.mkdtempSync(path.join(os.tmpdir(), "gda-unity-action-host-"));
    try {
      fs.copyFileSync(path.join(UNITY_DIR, "Editor/UnityActionHost.cs"),
                      path.join(dir, "UnityActionHost.cs"));
      const protocolDir = path.join(UNITY_DIR, "Protocol");
      for (const entry of fs.readdirSync(protocolDir)) {
        if (entry.endsWith(".cs")) {
          fs.copyFileSync(path.join(protocolDir, entry), path.join(dir, entry));
        }
      }
      fs.writeFileSync(path.join(dir, "Stubs.cs"), STUBS, "utf8");
      fs.writeFileSync(path.join(dir, "Probe.cs"), PROBE, "utf8");
      fs.writeFileSync(path.join(dir, "Probe.csproj"), [
        "<Project Sdk=\"Microsoft.NET.Sdk\">",
        "  <PropertyGroup>",
        "    <OutputType>Exe</OutputType>",
        "    <TargetFramework>net10.0</TargetFramework>",
        "    <NuGetAudit>false</NuGetAudit>",
        "    <EnableDefaultCompileItems>true</EnableDefaultCompileItems>",
        "  </PropertyGroup>",
        "</Project>",
      ].join("\n"), "utf8");
      const env = {
        ...process.env,
        DOTNET_NOLOGO: "1",
        DOTNET_CLI_TELEMETRY_OPTOUT: "1",
        DOTNET_CLI_HOME: dir,
        NUGET_PACKAGES: path.join(dir, "nuget"),
        TEMP: dir,
        TMP: dir,
      };
      const restore = Bun.spawnSync(["dotnet", "restore", "Probe.csproj", "--disable-build-servers"],
                                    { cwd: dir, env, timeout: 120000 });
      expect(restore.exitCode).toBe(0);
      const build = Bun.spawnSync(["dotnet", "build", "Probe.csproj", "--no-restore", "--disable-build-servers"],
                                  { cwd: dir, env, timeout: 120000 });
      expect(build.exitCode).toBe(0);
      const run = Bun.spawnSync(["dotnet", path.join(dir, "bin/Debug/net10.0/Probe.dll")],
                                { cwd: dir, env, timeout: 60000 });
      expect(run.exitCode).toBe(0);
      expect(run.stdout.toString()).toContain("UnityActionHostProbe failures=0");
    } finally {
      fs.rmSync(dir, { recursive: true, force: true });
    }
  }, 200000);
});
