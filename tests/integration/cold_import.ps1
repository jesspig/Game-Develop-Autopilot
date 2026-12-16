param(
    [Parameter(Mandatory)][string]$Godot,
    [Parameter(Mandatory)][string]$OutputRoot,
    [int]$FullCount = 3
)
$ErrorActionPreference = 'Stop'
$Godot = (Resolve-Path $Godot).Path
$repo = (Resolve-Path (Join-Path $PSScriptRoot '../..')).Path
$out = (New-Item -ItemType Directory -Path $OutputRoot).FullName
$bridge = Get-ChildItem (Join-Path $repo 'csharp_bridge/*.cs')
if (!$bridge) { throw "Missing bridge sources" }
$failed = $false
foreach ($force in 0, 1) {
    foreach ($kind in 'empty', 'bridge', 'native', 'full') {
        $count = if ($kind -eq 'full') { $FullCount } else { 1 }
        for ($i = 1; $i -le $count; $i++) {
            $case = "$out/$kind-$force-$i"
            $project = (New-Item -ItemType Directory "$case/project").FullName
            Set-Content "$project/project.godot" @('config_version=5', '[application]', 'config/name="ColdImport"', 'run/main_scene="res://Main.tscn"')
            Set-Content "$project/Main.tscn" @('[gd_scene format=3]', '[node name="Root" type="Node2D"]', '[node name="Child" type="Node" parent="."]')
            $addon = "$project/addons/game-develop-autopilot"
            if ($kind -eq 'bridge') {
                New-Item -ItemType Directory $addon | Out-Null
                $bridge | Copy-Item -Destination $addon
            } elseif ($kind -in 'native', 'full') {
                bun run gda-dev-tools deploy --debug --project $project
                if ($LASTEXITCODE) { throw "Deploy failed ($LASTEXITCODE)" }
                if ($kind -eq 'native') {
                    foreach ($source in $bridge) { Remove-Item -LiteralPath (Resolve-Path "$addon/$($source.Name)") }
                }
            }
            if (Test-Path "$project/.godot") { throw "Unexpected import cache" }
            Get-ChildItem $project -Recurse -File -Force | ForEach-Object {
                $_.FullName.Substring($project.Length + 1)
            } | Set-Content "$case/before.txt"
            $envs = @{ GDA_FORCE_HEADLESS = "$force"; GDA_DAEMON = "0" }
            foreach ($name in 'GDA_HOME', 'APPDATA', 'LOCALAPPDATA') {
                $envs[$name] = (New-Item -ItemType Directory "$case/$name").FullName
            }
            foreach ($phase in 'cold', 'warm') {
                $argsList = '--headless --editor --import --path "{0}" --log-file "{1}/{2}.log"' -f $project, $case, $phase
                $child = Start-Process $Godot -ArgumentList $argsList -Environment $envs -Wait -PassThru
                $code = $child.ExitCode
                "$kind $force $i $phase $code (0x{0:X8})" -f $code | Tee-Object -FilePath "$out/results.txt" -Append
                if ($code -ne 0) { $failed = $true }
            }
        }
    }
}
if ($failed) { exit 1 }
