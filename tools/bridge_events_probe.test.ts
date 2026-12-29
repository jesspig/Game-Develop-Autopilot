import { describe, expect, test } from "bun:test";
import fs from "node:fs";
import os from "node:os";
import path from "node:path";

const ROOT = path.resolve(import.meta.dir, "..");
const STUBS = `using System;
using System.Reflection;

namespace Godot {
  public class GodotObject {
    private bool _alive = true;
    public bool IsAlive => _alive;
    public static bool IsInstanceValid(GodotObject obj) => obj != null && obj._alive;
    public void Free() { _alive = false; }
    public virtual bool HasMethod(StringName method) =>
      GetType().GetMethod(method.ToString()) != null;
    public virtual void Call(StringName method, Variant[] args) {
      GetType().GetMethod(method.ToString())?.Invoke(this, Array.Empty<object>());
    }
  }
  public class RefCounted : GodotObject {}
  public class Variant {
    public object Value;
    public Variant(object value) { Value = value; }
    public static implicit operator Variant(GodotObject o) => new Variant(o);
  }
  public class StringName {
    private readonly string _value;
    public StringName(string value) { _value = value; }
    public override string ToString() => _value;
    public static implicit operator StringName(string value) => new StringName(value);
  }
  public static class GD {
    public static int Warnings;
    public static void PushWarning(string message) { Warnings++; }
    public static void PushError(string message) { }
  }
}

namespace Godot.Collections {
  public class Dictionary : System.Collections.Generic.Dictionary<string, object> {}
}

public partial class GdaCSharpBridge : Godot.RefCounted {
  private const BindingFlags MemberFlags =
    BindingFlags.Public | BindingFlags.NonPublic | BindingFlags.Instance | BindingFlags.Static;
  private BindingFlags ResolveFlags() => MemberFlags;
  private static Godot.GodotObject RequireObject(Godot.Variant v) => v?.Value as Godot.GodotObject;
  private static Godot.Collections.Dictionary Ok() =>
    new Godot.Collections.Dictionary { { "ok", true } };
  private static Godot.Collections.Dictionary Fail(string message) =>
    new Godot.Collections.Dictionary { { "ok", false }, { "error", message } };
  private static Godot.Variant WrapResult(object raw, int depth, ref string error) =>
    new Godot.Variant(raw);
  public int SubscriptionCount => _subscriptions.Count;
}
`;

const PROBE = `using System;
using Godot;

public static class BridgeEventsProbe {
  public class Source : GodotObject {
    public event Action Ping;
    public void Emit() => Ping?.Invoke();
  }
  public class Sink : GodotObject {
    public int Calls;
    public void OnPing() { Calls++; }
  }
  public static int Main() {
    int failures = 0;
    var bridge = new GdaCSharpBridge();
    var source = new Source();
    var sink = new Sink();
    var reply = bridge.subscribe(new Variant(source), "Ping", new Variant(sink), "OnPing");
    if (!(bool)reply["ok"]) { Console.WriteLine("subscribe failed"); return 1; }
    long token = (long)reply["token"];
    source.Emit();
    if (sink.Calls != 1) failures++;
    var health = bridge.subscriptionHealth((ulong)token);
    if (!(bool)health["ok"] || !health.ContainsKey("target_alive") || !(bool)health["target_alive"]) {
      Console.WriteLine("target_alive missing or false for live sink");
      failures++;
    }
    int warningsBefore = GD.Warnings;
    sink.Free();
    for (int i = 0; i < 5; i++) source.Emit();
    if (bridge.SubscriptionCount != 0) {
      Console.WriteLine("dead subscription leaked: " + bridge.SubscriptionCount);
      failures++;
    }
    if (GD.Warnings - warningsBefore > 1) {
      Console.WriteLine("unbounded warnings: " + (GD.Warnings - warningsBefore));
      failures++;
    }
    var deadHealth = bridge.subscriptionHealth((ulong)token);
    if ((bool)deadHealth["ok"] && (bool)deadHealth["target_alive"]) {
      Console.WriteLine("dead target still reported alive");
      failures++;
    }
    Console.WriteLine("BridgeEventsProbe failures=" + failures);
    return failures == 0 ? 0 : 1;
  }
}
`;

describe("BridgeEvents dead target cleanup", () => {
  test("prunes dead subscriptions and exposes target liveness via stub compilation", () => {
    const dir = fs.mkdtempSync(path.join(os.tmpdir(), "gda-bridge-events-"));
    try {
      fs.copyFileSync(path.join(ROOT, "csharp_bridge/BridgeEvents.cs"),
                      path.join(dir, "BridgeEvents.cs"));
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
      const build = Bun.spawnSync(["dotnet", "build", "Probe.csproj", "--disable-build-servers"],
                                  { cwd: dir, env, timeout: 120000 });
      expect(build.exitCode).toBe(0);
      const run = Bun.spawnSync(["dotnet", path.join(dir, "bin/Debug/net10.0/Probe.dll")],
                                { cwd: dir, env, timeout: 60000 });
      expect(run.exitCode).toBe(0);
      expect(run.stdout.toString()).toContain("BridgeEventsProbe failures=0");
    } finally {
      fs.rmSync(dir, { recursive: true, force: true });
    }
  }, 200000);
});
