import { expect, test } from "bun:test";
import fs from "node:fs";
import path from "node:path";

const godot = process.env.GODOT_BIN;
if (!godot) throw new Error("Set GODOT_BIN to the Godot .NET executable");
const packages = path.resolve(path.dirname(godot), "GodotSharp/Tools/nupkgs");
const parent = path.resolve(".handoff/evidence/T-17");
fs.mkdirSync(parent, { recursive: true });
const cwd = fs.mkdtempSync(path.join(parent, "net-"));
const env = {
  ...process.env, GDA_HOME: cwd, APPDATA: cwd, LOCALAPPDATA: cwd, DOTNET_CLI_HOME: cwd,
  DOTNET_CLI_TELEMETRY_OPTOUT: "1", DOTNET_NOLOGO: "1", NUGET_PACKAGES: path.join(cwd, "cache"),
  TEMP: cwd, TMP: cwd, TMPDIR: cwd,
};

function run(cmd: string[]) {
  const result = Bun.spawnSync({ cmd, env, cwd, timeout: 90000 });
  console.log(cwd, cmd, result.stdout.toString(), result.stderr.toString());
  expect(result.exitCode).toBe(0);
}

test("compile all bridge sources with the engine SDK", () => {
  const sources = ["BridgeCall", "BridgeConvert", "BridgeEvents", "BridgeGetSet", "GdaCSharpBridge", "GdaCSharpRuntime"];
  const testKit = ["GdaAssert", "GdaTestAttributes", "GdaTestCase", "GdaCSharpRunner", "GdScriptRef"];
  for (const name of sources) {
    fs.copyFileSync(`csharp_bridge/${name}.cs`, path.join(cwd, `${name}.cs`));
  }
  for (const name of testKit) {
    fs.copyFileSync(`tools/testkit/cs/${name}.cs`, path.join(cwd, `${name}.cs`));
  }
  console.log(sources);
  fs.writeFileSync(path.join(cwd, "NuGet.Config"),
    `<configuration><packageSources><clear/><add key="Godot" value="${packages.replaceAll("&", "&amp;")}"/></packageSources></configuration>`);
  fs.writeFileSync(path.join(cwd, "Bridge.csproj"), [
    `<Project Sdk="Godot.NET.Sdk/4.8.0">`,
    `<PropertyGroup><TargetFramework>net10.0</TargetFramework><NuGetAudit>false</NuGetAudit></PropertyGroup>`,
    `</Project>`,
  ].join("\n"));
  fs.copyFileSync("tests/guard/bridge/BridgeProbe.cs", path.join(cwd, "BridgeProbe.cs"));
  fs.writeFileSync(path.join(cwd, "project.godot"), [
    "config_version=5", "[application]", 'config/name="Bridge"', 'run/main_scene="res://Probe.tscn"',
    "[dotnet]", 'project/assembly_name="Bridge"',
  ].join("\n"));
  fs.writeFileSync(path.join(cwd, "Probe.tscn"), [
    "[gd_scene load_steps=2 format=3]", '[ext_resource type="Script" path="res://BridgeProbe.cs" id="1"]',
    '[node name="Probe" type="Node"]', 'script = ExtResource("1")',
  ].join("\n"));
  run(["dotnet", "build", "Bridge.csproj", "--disable-build-servers"]);
  const log = path.join(cwd, "godot.log");
  run([path.resolve(godot), "--headless", "--path", cwd, "--log-file", log, "--quit-after", "120"]);
  expect(fs.readFileSync(log, "utf8")).toContain("Bridge probe failures=0");
}, 200000);
