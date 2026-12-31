param(
  [string]$Version = "",
  [string]$Archive = "",
  [string]$Project = "",
  [string]$Backend = "",
  [switch]$Skills,
  [switch]$SkillsProject,
  [switch]$NoSkills,
  [switch]$NoPlugin,
  [switch]$SkipChecksum,
  [switch]$DryRun
)

$ErrorActionPreference = "Stop"
$GithubBase = if ($env:GDA_GITHUB_BASE) { $env:GDA_GITHUB_BASE.TrimEnd("/") } else { "https://github.com/jesspig/Game-Develop-Autopilot/releases" }
$GitignoreBegin = "# >>> GDA managed (project install) >>>"
$GitignoreEnd = "# <<< GDA managed (project install) <<<"
$GdaSkills = @("gda-bootstrap", "gda-command-composition", "gda-project-authoring", "gda-project-restructure", "gda-runtime-verification", "gda-safe-operations")

if ($NoSkills -and ($Skills -or $SkillsProject)) {
  throw "-NoSkills cannot be combined with -SkillsProject"
}
if ($Backend -ne "" -and $Backend -ne "godot" -and $Backend -ne "unity") {
  throw "invalid backend: $Backend (expected godot or unity)"
}
if ($Skills -or -not $NoSkills) { $SkillsProject = $true }
if ($SkipChecksum) {
  Write-Warning "-SkipChecksum is deprecated and has no effect; checksum verification is mandatory"
}

function Resolve-Latest {
  try {
    $release = Invoke-RestMethod -Uri "https://api.github.com/repos/jesspig/Game-Develop-Autopilot/releases/latest" `
      -Headers @{ "User-Agent" = "gda-install" } -TimeoutSec 30
    if ([string]::IsNullOrEmpty($release.tag_name)) { throw "empty tag_name" }
    return $release.tag_name
  } catch {
    throw "cannot resolve the latest release; pass -Version <version>: $($_.Exception.Message)"
  }
}

function Resolve-ProjectBackend([string]$Dir) {
  $godot = Test-Path -LiteralPath (Join-Path $Dir "project.godot") -PathType Leaf
  $unity = Test-Path -LiteralPath (Join-Path $Dir "ProjectSettings/ProjectVersion.txt") -PathType Leaf
  if ($Backend -eq "godot") { return $(if ($godot) { "godot" } else { "" }) }
  if ($Backend -eq "unity") { return $(if ($unity) { "unity" } else { "" }) }
  if ($godot -and $unity) { throw "ambiguous project root at ${Dir}: pass -Backend godot|unity" }
  if ($godot) { return "godot" }
  if ($unity) { return "unity" }
  return ""
}

function Find-ProjectRoot([string]$Start) {
  $dir = (Get-Item -LiteralPath $Start -ErrorAction Stop).FullName
  while ($true) {
    $detected = Resolve-ProjectBackend $dir
    if (-not [string]::IsNullOrEmpty($detected)) {
      $script:Backend = $detected
      return $dir
    }
    $parent = Split-Path $dir -Parent
    if ([string]::IsNullOrEmpty($parent) -or $parent -eq $dir) { return $null }
    $dir = $parent
  }
}

function Get-Platform {
  $arch = $env:PROCESSOR_ARCHITECTURE
  if ($arch -eq "x86" -and -not [string]::IsNullOrEmpty($env:PROCESSOR_ARCHITEW6432)) { $arch = $env:PROCESSOR_ARCHITEW6432 }
  if ($arch -eq "AMD64" -or $arch -eq "x86_64") {
    return @{ Platform = "windows-x64"; Ext = "zip" }
  }
  throw "unsupported Windows architecture: $arch"
}

$projectInput = $Project
$projectSource = ""
if (-not [string]::IsNullOrEmpty($env:GDA_PROJECT) -and [string]::IsNullOrEmpty($Project)) {
  $Project = $env:GDA_PROJECT
  $projectInput = $Project
}
if (-not [string]::IsNullOrEmpty($Project)) {
  $resolved = Get-Item -LiteralPath $Project -ErrorAction SilentlyContinue
  if ($null -eq $resolved) { throw "project directory not found: $projectInput" }
  $detected = Resolve-ProjectBackend $resolved.FullName
  if ([string]::IsNullOrEmpty($detected) -and -not [string]::IsNullOrEmpty($Backend)) {
    $saved = $Backend
    $Backend = ""
    $other = Resolve-ProjectBackend $resolved.FullName
    $Backend = $saved
    if (-not [string]::IsNullOrEmpty($other)) {
      throw "-Backend $saved does not match project markers ($other): $projectInput"
    }
  }
  if ([string]::IsNullOrEmpty($detected)) {
    throw "not a Godot or Unity project (project.godot and ProjectSettings/ProjectVersion.txt missing): $projectInput"
  }
  $Backend = $detected
  $Project = $resolved.FullName
  $projectSource = "explicit"
} else {
  $cwd = (Get-Location).Path
  $detected = Resolve-ProjectBackend $cwd
  if (-not [string]::IsNullOrEmpty($detected)) {
    $Project = $cwd
    $Backend = $detected
    $projectSource = "cwd"
  } else {
    $Project = Find-ProjectRoot $cwd
    if ($null -ne $Project) {
      $projectSource = if ($cwd -eq $Project) { "cwd" } else { "parent" }
    }
  }
}
if ([string]::IsNullOrEmpty($Project)) {
  throw "no Godot or Unity project found; run inside a project or pass -Project <dir>. No files were changed."
}
$dataRoot = Join-Path $Project ".gda"
$prefix = Join-Path $dataRoot "bin"
$cacheRoot = Join-Path $dataRoot "cache"

function Write-ProjectMarker([bool]$PluginReady, [bool]$SkillsReady) {
  $utf8NoBom = New-Object System.Text.UTF8Encoding($false)
  if (-not (Test-Path -LiteralPath (Join-Path $dataRoot ".gitignore") -PathType Leaf)) {
    [IO.File]::WriteAllText((Join-Path $dataRoot ".gitignore"), "*`n", $utf8NoBom)
  }
  if (-not (Test-Path -LiteralPath (Join-Path $dataRoot ".gdignore") -PathType Leaf)) {
    [IO.File]::WriteAllText((Join-Path $dataRoot ".gdignore"), "", $utf8NoBom)
  }
  $marker = [ordered]@{
    schema_version = 1
    scope = "project"
    version = $Version
    components = [ordered]@{ cli = $true; plugin = $PluginReady; skills = $SkillsReady }
  }
  $markerTmp = Join-Path $dataRoot "install.json.new-$PID"
  [IO.File]::WriteAllText($markerTmp, (($marker | ConvertTo-Json -Depth 3) + [Environment]::NewLine), $utf8NoBom)
  Move-Item -LiteralPath $markerTmp -Destination (Join-Path $dataRoot "install.json") -Force
}

function Update-Gitignore {
  $file = Join-Path $Project ".gitignore"
  if ((Test-Path -LiteralPath $file) -and -not (Test-Path -LiteralPath $file -PathType Leaf)) {
    throw "cannot update ${file}: not a regular file"
  }
  $lines = if (Test-Path -LiteralPath $file -PathType Leaf) { @(Get-Content -LiteralPath $file) } else { @() }
  $begin = 0
  $end = 0
  $inside = $false
  $body = New-Object System.Collections.Generic.List[string]
  foreach ($line in $lines) {
    if ($line -ceq $GitignoreBegin) {
      if ($end -gt 0) { throw "corrupt GDA managed block in ${file}: end marker before begin marker" }
      $begin++
      $inside = $true
      continue
    }
    if ($line -ceq $GitignoreEnd) {
      if ($begin -eq 0) { throw "corrupt GDA managed block in ${file}: end marker without begin marker" }
      $end++
      $inside = $false
      continue
    }
    if (-not $inside) { $body.Add($line) }
  }
  if ($begin -ne $end -or $begin -gt 1) {
    throw "corrupt GDA managed block in ${file}: expected one matched begin/end pair, found $begin/$end"
  }
  while ($body.Count -gt 0 -and [string]::IsNullOrEmpty($body[$body.Count - 1])) { $body.RemoveAt($body.Count - 1) }
  $block = New-Object System.Collections.Generic.List[string]
  foreach ($line in $body) { $block.Add($line) }
  $block.Add($GitignoreBegin)
  $block.Add("/.gda/")
  if ($Backend -eq "unity") {
    $block.Add("/Assets/GdaUnityBridge/")
    $block.Add("/Assets/.gda-install-*/")
    $block.Add("/Assets/.game-develop-autopilot.old-*/")
  } else {
    $block.Add("/addons/game-develop-autopilot/")
    $block.Add("/addons/.gda-install-*/")
    $block.Add("/addons/.game-develop-autopilot.old-*/")
  }
  if (-not $NoSkills) {
    foreach ($skill in $GdaSkills) {
      if (Test-Path -LiteralPath (Join-Path $Project ".agents/skills/$skill/SKILL.md") -PathType Leaf) {
        $block.Add("/.agents/skills/$skill/")
      }
    }
  }
  $block.Add($GitignoreEnd)
  $tmp = "$file.gda-install-tmp-$PID"
  [IO.File]::WriteAllLines($tmp, $block.ToArray(), $utf8NoBom)
  Move-Item -LiteralPath $tmp -Destination $file -Force
}

function Write-UpdateManifest([string]$File) {
  $manifestDir = Join-Path $dataRoot "cache/manifests"
  [IO.Directory]::CreateDirectory($manifestDir) | Out-Null
  $digest = (Get-FileHash -LiteralPath $File -Algorithm SHA256).Hash.ToLower()
  $size = (Get-Item -LiteralPath $File).Length
  $fetchedAt = (Get-Date).ToUniversalTime().ToString("yyyy-MM-ddTHH:mm:ssZ")
  $manifest = [ordered]@{
    artifact = "cli"
    version = $Version
    source = "github"
    asset = $asset
    sha256 = $digest
    size = $size
    platform = $platform
    lang = ""
    fetched_at = $fetchedAt
    builtin = $false
  }
  $tmp = Join-Path $manifestDir "cli-$Version.json.$PID"
  [IO.File]::WriteAllText($tmp, (($manifest | ConvertTo-Json) + [Environment]::NewLine), $utf8NoBom)
  Move-Item -LiteralPath $tmp -Destination (Join-Path $manifestDir "cli-$Version.json") -Force
}

function Assert-Checksum([string]$File, [string]$Sums, [string]$Name) {
  if ([string]::IsNullOrEmpty($Name)) { $Name = $asset }
  if (-not (Test-Path $Sums)) {
    if (-not (Test-Path -LiteralPath $Sums)) { throw "checksum file missing: $Sums" }
  }
  $line = Get-Content -LiteralPath $Sums | Where-Object {
    $parts = $_ -split '\s+'
    $parts.Count -ge 2 -and ($parts[0] -eq $Name -or $parts[-1] -eq $Name)
  } | Select-Object -First 1
  if (-not $line) {
    if ($SkipChecksum) { throw "$Name is not listed in $Sums; -SkipChecksum cannot install an unverified archive" }
    throw "$Name is not listed in $Sums"
  }
  $parts = $line -split '\s+'
  $expected = if ($parts[0] -eq $Name) { $parts[1] } else { $parts[0] }
  $actual = (Get-FileHash -LiteralPath $File -Algorithm SHA256).Hash.ToLower()
  if ($expected.ToLower() -ne $actual) { throw "checksum mismatch for $Name" }
}

function Assert-ArchiveEntries([string]$Archive, [string]$DestinationPath) {
  Add-Type -AssemblyName System.IO.Compression.FileSystem -ErrorAction SilentlyContinue
  Add-Type -AssemblyName System.IO.Compression.ZipFile -ErrorAction SilentlyContinue
  $zip = [System.IO.Compression.ZipFile]::OpenRead($Archive)
  try {
    $root = [IO.Path]::GetFullPath($DestinationPath).TrimEnd([IO.Path]::DirectorySeparatorChar) + [IO.Path]::DirectorySeparatorChar
    $label = Split-Path $Archive -Leaf
    foreach ($entry in $zip.Entries) {
      $name = $entry.FullName
      if ([string]::IsNullOrEmpty($name) -or $name.StartsWith("/") -or $name.Contains("\") -or
          $name -match '^[A-Za-z]:' -or ($name -split '/') -contains '..') {
        throw "unsafe archive entry in ${label}: $name"
      }
      $unixMode = ($entry.ExternalAttributes -shr 16) -band 0xFFFF
      if ((($unixMode -band 0xF000) -eq 0xA000) -or (($entry.ExternalAttributes -band 0x400) -ne 0)) {
        throw "unsafe archive entry (symlink/reparse point) in ${label}: $name"
      }
      $target = [IO.Path]::GetFullPath((Join-Path $root ($name -replace '/', [IO.Path]::DirectorySeparatorChar)))
      if (-not $target.StartsWith($root, [StringComparison]::OrdinalIgnoreCase)) {
        throw "archive entry escapes destination in ${label}: $name"
      }
    }
  } finally {
    $zip.Dispose()
  }
}

if ($Version -eq "") { $Version = $env:GDA_VERSION }
if ($Version -eq "") {
  if ($Archive -ne "") {
    if ((Test-Path -LiteralPath $Archive -PathType Container) -and (Test-Path -LiteralPath (Join-Path $Archive "VERSION"))) {
      $Version = (Get-Content -LiteralPath (Join-Path $Archive "VERSION") -Raw).Trim()
    } else {
      throw "a version is required with -Archive (-Version or GDA_VERSION)"
    }
  } else {
    $Version = Resolve-Latest
  }
}
$Version = $Version.Trim() -replace '^v', ''
if ($Version -notmatch '^[0-9]+\.[0-9]+\.[0-9]+(?:-[A-Za-z0-9.-]+)?$') {
  throw "invalid version: $Version"
}

$platformInfo = Get-Platform
$platform = $platformInfo.Platform
$ext = $platformInfo.Ext
$asset = "gda-$Version-$platform.$ext"
$cacheDir = Join-Path $cacheRoot "cli\$Version\$platform"
$sumsPath = Join-Path $cacheDir "sha256sums.txt"
$assetPath = Join-Path $cacheDir $asset
$pluginSums = $sumsPath
$assetTag = ""
$utf8NoBom = New-Object System.Text.UTF8Encoding($false)

if ($Archive -ne "") {
  $source = if (Test-Path -LiteralPath $Archive -PathType Container) { Join-Path $Archive $asset } else { $Archive }
  $archiveSums = if (Test-Path -LiteralPath $Archive -PathType Container) {
    Join-Path $Archive "sha256sums.txt"
  } else {
    Join-Path (Split-Path $Archive -Parent) "sha256sums.txt"
  }
  if (-not (Test-Path -LiteralPath $source)) { throw "archive not found: $source" }
  $pluginSums = $archiveSums
  if ($DryRun) {
    Write-Output "[dry-run] [IO.Directory]::CreateDirectory($cacheDir)"
    Write-Output "[dry-run] Copy-Item $source -> $assetPath"
  } else {
    [IO.Directory]::CreateDirectory($cacheDir) | Out-Null
    Copy-Item -LiteralPath $source -Destination $assetPath -Force
    Assert-Checksum $assetPath $archiveSums
    Write-UpdateManifest $assetPath
  }
} else {
  foreach ($tag in @("v$Version", "$Version")) {
    $url = "$GithubBase/download/$tag/$asset"
    if ($DryRun) {
      Write-Output "[dry-run] [IO.Directory]::CreateDirectory($cacheDir)"
      Write-Output "[dry-run] Invoke-WebRequest $url -> $assetPath"
      $assetTag = $tag
      break
    }
    try {
      [IO.Directory]::CreateDirectory($cacheDir) | Out-Null
      Invoke-WebRequest -Uri $url -OutFile $assetPath -UseBasicParsing -TimeoutSec 60
      $assetTag = $tag
      break
    } catch {
      Write-Warning "download failed: $url"
    }
  }
  if ($assetTag -eq "") {
    throw "download failed for gda $Version ($platform); use -Archive with a local release asset"
  }
  $pluginSums = $sumsPath
  $sumsUrl = "$GithubBase/download/$assetTag/sha256sums.txt"
  if ($DryRun) {
    Write-Output "[dry-run] Invoke-WebRequest $sumsUrl -> $sumsPath"
  } else {
    try {
      Invoke-WebRequest -Uri $sumsUrl -OutFile $sumsPath -UseBasicParsing -TimeoutSec 30
    } catch {
      throw "cannot download $sumsUrl; checksum manifest is required"
    }
    Assert-Checksum $assetPath $sumsPath
    Write-UpdateManifest $assetPath
  }
}

if ($DryRun) {
  Write-Output "[dry-run] install gda $Version to $(Join-Path $prefix 'gda.exe')"
  if (-not $NoPlugin) {
    $pluginLabel = if ($Backend -eq "unity") { 'Assets\GdaUnityBridge' } else { 'addons\game-develop-autopilot' }
    Write-Output "[dry-run] verify addons.zip and extract to $(Join-Path $Project $pluginLabel) (plugin)"
  } else {
    Write-Output "[dry-run] plugin skipped"
  }
  if ($SkillsProject) {
    Write-Output "[dry-run] copy skills/ to $(Join-Path $Project '.agents\skills')"
  } else {
    Write-Output "[dry-run] skills skipped"
  }
  Write-Output "[dry-run] initialize project installation at $dataRoot"
  exit 0
}

$unpack = Join-Path $cacheDir "unpacked"
if (Test-Path -LiteralPath $unpack) { Remove-Item -LiteralPath $unpack -Recurse -Force }
Assert-ArchiveEntries $assetPath $unpack
Expand-Archive -LiteralPath $assetPath -DestinationPath $unpack -Force
$bin = Get-ChildItem -LiteralPath $unpack -Recurse -File | Where-Object { $_.Name -eq "gda.exe" -or $_.Name -eq "gda" } | Select-Object -First 1
if (-not $bin) { throw "no gda binary in $unpack" }

$pluginReady = $false
if (-not $NoPlugin) {
  $pluginZip = Join-Path $cacheDir "addons.zip"
  if ((Test-Path -LiteralPath $Archive -PathType Container) -and (Test-Path -LiteralPath (Join-Path $Archive "addons.zip") -PathType Leaf)) {
    Copy-Item -LiteralPath (Join-Path $Archive "addons.zip") -Destination $pluginZip -Force
  } elseif ($Archive -ne "") {
    throw "addons.zip not found in -Archive: $Archive"
  } else {
    $pluginUrl = "$GithubBase/download/$assetTag/addons.zip"
    try {
      Invoke-WebRequest -Uri $pluginUrl -OutFile $pluginZip -UseBasicParsing -TimeoutSec 60
    } catch {
      throw "cannot download $pluginUrl; addons.zip is required"
    }
  }
  Assert-Checksum $pluginZip $pluginSums "addons.zip"
  $pluginUnpack = Join-Path $cacheDir "addons-unpacked"
  if (Test-Path -LiteralPath $pluginUnpack) { Remove-Item -LiteralPath $pluginUnpack -Recurse -Force }
  Assert-ArchiveEntries $pluginZip $pluginUnpack
  Expand-Archive -LiteralPath $pluginZip -DestinationPath $pluginUnpack -Force
  if ($Backend -eq "unity") {
    $unitySource = Join-Path $pluginUnpack "unity\GdaUnityBridge"
    if (-not (Test-Path -LiteralPath (Join-Path $unitySource "Protocol\GcpServer.cs") -PathType Leaf) -or
        -not (Test-Path -LiteralPath (Join-Path $unitySource "Editor\GdaUnityBootstrap.cs") -PathType Leaf)) {
      throw "addons.zip did not contain unity/GdaUnityBridge/Protocol and Editor sources"
    }
    $assetsRoot = Join-Path $Project "Assets"
    [IO.Directory]::CreateDirectory($assetsRoot) | Out-Null
    $unityTarget = Join-Path $assetsRoot "GdaUnityBridge"
    $id = [guid]::NewGuid().ToString("N")
    $stage = Join-Path $assetsRoot ".gda-install-$id"
    [IO.Directory]::CreateDirectory($stage) | Out-Null
    $candidate = Join-Path $stage "bridge"
    try {
      try {
        Copy-Item -LiteralPath $unitySource -Destination $candidate -Recurse -Force -ErrorAction Stop
        if (-not (Test-Path -LiteralPath (Join-Path $candidate "Protocol\GcpServer.cs") -PathType Leaf)) {
          throw "missing Unity bridge"
        }
      } catch {
        throw "failed to stage Unity bridge; target unchanged: $_"
      }
      $unityBackup = ""
      if (Test-Path -LiteralPath $unityTarget -PathType Container) {
        $unityBackup = Join-Path $assetsRoot ".game-develop-autopilot.old-$(Get-Date -Format yyyyMMddHHmmss)-$id"
        [IO.Directory]::Move($unityTarget, $unityBackup)
      }
      try {
        [IO.Directory]::Move($candidate, $unityTarget)
      } catch {
        if (-not $unityBackup) { throw "failed to install Unity bridge; no previous installation: $_" }
        try { [IO.Directory]::Move($unityBackup, $unityTarget) } catch {
          throw "failed to install Unity bridge; restore failed, backup retained at $unityBackup"
        }
        throw "failed to install Unity bridge; previous version was restored"
      }
    } finally {
      Remove-Item -LiteralPath $stage -Recurse -Force -ErrorAction SilentlyContinue
    }
    $pluginReady = $true
    Write-Output "installed Unity bridge to $unityTarget"
  } else {
  $addonSource = Join-Path $pluginUnpack "addons\game-develop-autopilot"
  if (-not (Test-Path -LiteralPath (Join-Path $addonSource "game-develop-autopilot.gdextension") -PathType Leaf)) {
    throw "addons.zip did not contain addons/game-develop-autopilot/game-develop-autopilot.gdextension"
  }
  $addonsRoot = Join-Path $Project "addons"
  [IO.Directory]::CreateDirectory($addonsRoot) | Out-Null
  $addonTarget = Join-Path $addonsRoot "game-develop-autopilot"
  $id = [guid]::NewGuid().ToString("N")
  $stage = Join-Path $addonsRoot ".gda-install-$id"
  [IO.Directory]::CreateDirectory($stage) | Out-Null
  $candidate = Join-Path $stage "plugin"
  try {
    try {
      Copy-Item -LiteralPath $addonSource -Destination $candidate -Recurse -Force -ErrorAction Stop
      if (-not (Test-Path -LiteralPath (Join-Path $candidate "game-develop-autopilot.gdextension") -PathType Leaf)) {
        throw "missing extension"
      }
    } catch {
      throw "failed to stage plugin; target unchanged: $_"
    }
    $addonBackup = ""
    if (Test-Path -LiteralPath $addonTarget -PathType Container) {
      $addonBackup = Join-Path $addonsRoot ".game-develop-autopilot.old-$(Get-Date -Format yyyyMMddHHmmss)-$id"
      [IO.Directory]::Move($addonTarget, $addonBackup)
    }
    try {
      [IO.Directory]::Move($candidate, $addonTarget)
    } catch {
      if (-not $addonBackup) { throw "failed to install plugin; no previous installation: $_" }
      try { [IO.Directory]::Move($addonBackup, $addonTarget) } catch {
        throw "failed to install plugin; restore failed, backup retained at $addonBackup"
      }
      throw "failed to install plugin; previous version was restored"
    }
  } finally {
    Remove-Item -LiteralPath $stage -Recurse -Force -ErrorAction SilentlyContinue
  }
  $pluginReady = $true
  Write-Output "installed plugin to $addonTarget"
  }
} else {
  Write-Output "plugin: skipped (-NoPlugin)"
}

$skillsReady = $false
if ($SkillsProject) {
  $skillsDir = Join-Path $Project ".agents\skills"
  $scriptDir = if ([string]::IsNullOrEmpty($PSCommandPath)) { "" } else { Split-Path $PSCommandPath -Parent }
  $skillsSource = if ($scriptDir -eq "") { "" } else { Join-Path (Split-Path $scriptDir -Parent) "skills" }
  $unpackedSkills = Join-Path $unpack "skills"
  if ((Test-Path -LiteralPath $unpackedSkills -PathType Container) -and (Test-Path -LiteralPath (Join-Path $unpackedSkills "gda-bootstrap\SKILL.md") -PathType Leaf)) {
    $skillsSource = $unpackedSkills
  }
  if (-not (Test-Path -LiteralPath (Join-Path $skillsSource "gda-bootstrap\SKILL.md") -PathType Leaf)) {
    if ($Archive -ne "" -or $assetTag -eq "") {
      throw "skill books are not available at $skillsSource; run the installer from a source tree that contains skills/"
    }
    $skillsZip = Join-Path $cacheDir "skills.zip"
    Invoke-WebRequest -Uri "$GithubBase/download/$assetTag/skills.zip" -OutFile $skillsZip -UseBasicParsing -TimeoutSec 60
    Assert-Checksum $skillsZip $pluginSums "skills.zip"
    $skillsUnpack = Join-Path $cacheDir "skills-unpacked"
    if (Test-Path -LiteralPath $skillsUnpack) { Remove-Item -LiteralPath $skillsUnpack -Recurse -Force }
    Assert-ArchiveEntries $skillsZip $skillsUnpack
    Expand-Archive -LiteralPath $skillsZip -DestinationPath $skillsUnpack -Force
    $skillsSource = Join-Path $skillsUnpack "skills"
  }
  if (-not (Test-Path -LiteralPath (Join-Path $skillsSource "gda-bootstrap\SKILL.md") -PathType Leaf)) {
    throw "skill books are not available at $skillsSource"
  }
  [IO.Directory]::CreateDirectory($skillsDir) | Out-Null
  Get-ChildItem -LiteralPath $skillsSource -Directory | ForEach-Object {
    Copy-Item -LiteralPath $_.FullName -Destination $skillsDir -Recurse -Force
  }
  if (-not (Test-Path -LiteralPath (Join-Path $skillsDir "gda-bootstrap\SKILL.md") -PathType Leaf)) {
    throw "skills install did not produce $(Join-Path $skillsDir 'gda-bootstrap\SKILL.md')"
  }
  $skillsReady = $true
  Write-Output "installed skills to $skillsDir"
} else {
  Write-Output "skills: skipped"
}

[IO.Directory]::CreateDirectory($prefix) | Out-Null
$target = Join-Path $prefix "gda.exe"
$tmp = "$target.new-$PID"
$old = ""
Copy-Item -LiteralPath $bin.FullName -Destination $tmp -Force
if (Test-Path -LiteralPath $target) {
  $old = "$target.old-$([guid]::NewGuid().ToString('N'))"
  Move-Item -LiteralPath $target -Destination $old
}
try {
  Move-Item -LiteralPath $tmp -Destination $target -ErrorAction Stop
} catch {
  Remove-Item -LiteralPath $tmp -Force -ErrorAction SilentlyContinue
  if (-not $old) { throw "failed to install new binary; no previous installation" }
  try { Move-Item -LiteralPath $old -Destination $target -ErrorAction Stop } catch {
    throw "failed to install new binary; restore failed, backup retained at $old"
  }
  throw "failed to install new binary; previous version was restored"
}
Write-Output "installed gda $Version to $target"
Write-Output "project: $Project ($projectSource)"

Write-ProjectMarker $pluginReady $skillsReady
Update-Gitignore
Write-Output "updated GDA managed block in $(Join-Path $Project '.gitignore')"
Write-Output "initialized project installation at $dataRoot"
Write-Output "next: $target --version"
Write-Output "next: $target commands --format json"
Write-Output "next: $target discover --instances"