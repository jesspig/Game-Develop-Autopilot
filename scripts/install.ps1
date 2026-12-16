param(
  [string]$Version = "",
  [string]$Prefix = "",
  [string]$Archive = "",
  [string]$Project = "",
  [switch]$Skills,
  [switch]$SkillsProject,
  [switch]$NoPath,
  [switch]$NoPlugin,
  [switch]$SkipChecksum,
  [switch]$DryRun
)

$ErrorActionPreference = "Stop"
$GithubBase = if ($env:GDA_GITHUB_BASE) { $env:GDA_GITHUB_BASE.TrimEnd("/") } else { "https://github.com/jesspig/Game-Develop-Autopilot/releases" }

if ($Skills -and $SkillsProject) {
  throw "--skills and --skills-project are mutually exclusive"
}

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

function Find-ProjectRoot([string]$Start) {
  $dir = (Get-Item -LiteralPath $Start -ErrorAction Stop).FullName
  while ($true) {
    if (Test-Path (Join-Path $dir "project.godot") -PathType Leaf) { return $dir }
    $parent = Split-Path $dir -Parent
    if ([string]::IsNullOrEmpty($parent) -or $parent -eq $dir) { return $null }
    $dir = $parent
  }
}

function Get-Platform {
  $arch = $env:PROCESSOR_ARCHITECTURE
  if ($arch -eq "AMD64" -or $arch -eq "x86_64") {
    return @{ Platform = "windows-x64"; Ext = "zip" }
  }
  throw "unsupported Windows architecture: $arch"
}

function Write-UpdateManifest([string]$File) {
  $manifestDir = Join-Path $HOME ".game-develop-autopilot\cache\manifests"
  New-Item -ItemType Directory -Force -Path $manifestDir | Out-Null
  $digest = (Get-FileHash $File -Algorithm SHA256).Hash.ToLower()
  $size = (Get-Item $File).Length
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
  ($manifest | ConvertTo-Json) | Set-Content -Path $tmp -Encoding utf8
  Move-Item -Force $tmp (Join-Path $manifestDir "cli-$Version.json")
}

function Assert-Checksum([string]$File, [string]$Sums, [string]$Name) {
  if ([string]::IsNullOrEmpty($Name)) { $Name = $asset }
  if (-not (Test-Path $Sums)) {
    throw "checksum file missing: $Sums"
  }
  $line = Get-Content $Sums | Where-Object {
    $parts = $_ -split '\s+'
    $parts.Count -ge 2 -and ($parts[0] -eq $Name -or $parts[-1] -eq $Name)
  } | Select-Object -First 1
  if (-not $line) {
    if ($SkipChecksum) { throw "$Name is not listed in $Sums; -SkipChecksum cannot install an unverified archive" }
    throw "$Name is not listed in $Sums"
  }
  $parts = $line -split '\s+'
  $expected = if ($parts[0] -eq $Name) { $parts[1] } else { $parts[0] }
  $actual = (Get-FileHash $File -Algorithm SHA256).Hash.ToLower()
  if ($expected.ToLower() -ne $actual) { throw "checksum mismatch for $Name" }
}

$projectInput = $Project
$projectSource = ""
if ([string]::IsNullOrEmpty($Project) -and $env:GDA_PROJECT) {
  $Project = $env:GDA_PROJECT
  $projectInput = $Project
}
if (-not [string]::IsNullOrEmpty($Project)) {
  $resolved = Get-Item -LiteralPath $Project -ErrorAction SilentlyContinue
  if ($null -eq $resolved -or -not (Test-Path (Join-Path $resolved.FullName "project.godot") -PathType Leaf)) {
    throw "not a Godot project (project.godot missing): $projectInput"
  }
  $Project = $resolved.FullName
  $projectSource = "explicit"
} elseif (-not $NoPlugin -or $SkillsProject) {
  $Project = Find-ProjectRoot (Get-Location).Path
  if ($null -ne $Project) {
    $projectSource = if ((Get-Location).Path -eq $Project) { "cwd" } else { "parent" }
  }
}
if ($SkillsProject -and [string]::IsNullOrEmpty($Project)) {
  throw "-SkillsProject requires a Godot project; pass -Project <dir>"
}

if ($Version -eq "") { $Version = $env:GDA_VERSION }
if ($Version -eq "") {
  if ($Archive -ne "") {
    if ((Test-Path $Archive -PathType Container) -and (Test-Path (Join-Path $Archive "VERSION"))) {
      $Version = (Get-Content (Join-Path $Archive "VERSION") -Raw).Trim()
    } else {
      throw "a version is required with -Archive (-Version or GDA_VERSION)"
    }
  } else {
    $Version = Resolve-Latest
  }
}
$Version = $Version.Trim()
$Version = $Version -replace '^v', ''

$platformInfo = Get-Platform
$platform = $platformInfo.Platform
$ext = $platformInfo.Ext
if ($Prefix -eq "") { $Prefix = Join-Path $HOME ".game-develop-autopilot\bin" }
$asset = "gda-$Version-$platform.$ext"
$cacheDir = Join-Path $HOME ".game-develop-autopilot\cache\cli\$Version\$platform"
$sumsPath = Join-Path $cacheDir "sha256sums.txt"
$assetPath = Join-Path $cacheDir $asset
$pluginSums = $sumsPath
$assetTag = ""

if ($Archive -ne "") {
  $source = if (Test-Path $Archive -PathType Container) { Join-Path $Archive $asset } else { $Archive }
  $archiveSums = if (Test-Path $Archive -PathType Container) {
    Join-Path $Archive "sha256sums.txt"
  } else {
    Join-Path (Split-Path $Archive -Parent) "sha256sums.txt"
  }
  if (-not (Test-Path $source)) { throw "archive not found: $source" }
  $pluginSums = $archiveSums
  if ($DryRun) {
    Write-Output "[dry-run] New-Item -ItemType Directory -Force -Path $cacheDir"
    Write-Output "[dry-run] Copy-Item $source -> $assetPath"
  } else {
    New-Item -ItemType Directory -Force -Path $cacheDir | Out-Null
    Copy-Item -Force $source $assetPath
    Assert-Checksum $assetPath $archiveSums
    Write-UpdateManifest $assetPath
  }
} else {
  foreach ($tag in @("v$Version", "$Version")) {
    $url = "$GithubBase/download/$tag/$asset"
    if ($DryRun) {
      Write-Output "[dry-run] New-Item -ItemType Directory -Force -Path $cacheDir"
      Write-Output "[dry-run] Invoke-WebRequest $url -> $assetPath"
      $assetTag = $tag
      break
    }
    try {
      New-Item -ItemType Directory -Force -Path $cacheDir | Out-Null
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
  $targetLabel = Join-Path $Prefix "gda.exe"
  Write-Output "[dry-run] install gda $Version to $targetLabel"
  if (-not [string]::IsNullOrEmpty($Project) -and -not $NoPlugin) {
    Write-Output "[dry-run] verify addons.zip and extract to $(Join-Path $Project 'addons\game-develop-autopilot') (plugin)"
  } else {
    Write-Output "[dry-run] plugin skipped"
  }
  if ($Skills) {
    Write-Output "[dry-run] copy skills/ to $(Join-Path $HOME '.agents\skills')"
  } elseif ($SkillsProject) {
    Write-Output "[dry-run] copy skills/ to $(Join-Path $Project '.agents\skills')"
  } else {
    Write-Output "[dry-run] skills skipped"
  }
  exit 0
}

$unpack = Join-Path $cacheDir "unpacked"

if (Test-Path $unpack) { Remove-Item -Recurse -Force $unpack }
New-Item -ItemType Directory -Force -Path $unpack | Out-Null
Expand-Archive -Path $assetPath -DestinationPath $unpack -Force
$bin = Get-ChildItem $unpack -Recurse -File | Where-Object { $_.Name -eq "gda.exe" -or $_.Name -eq "gda" } | Select-Object -First 1
if (-not $bin) { throw "no gda binary in $unpack" }

New-Item -ItemType Directory -Force -Path $Prefix | Out-Null
$target = Join-Path $Prefix "gda.exe"
$tmp = "$target.new-$PID"
$old = ""
Copy-Item -Force $bin.FullName $tmp
if (Test-Path $target) {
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

if (-not $NoPath) {
  $userPath = [Environment]::GetEnvironmentVariable("Path", "User")
  $parts = @($userPath -split ";" | Where-Object { $_ -ne "" })
  $prefixKey = $Prefix.TrimEnd([char[]]@("\", "/")).ToLowerInvariant()
  $alreadyPresent = @($parts | Where-Object { $_.TrimEnd([char[]]@("\", "/")).ToLowerInvariant() -eq $prefixKey }).Count -gt 0
  if (-not $alreadyPresent) {
    $newPath = (($parts + $Prefix) -join ";")
    [Environment]::SetEnvironmentVariable("Path", $newPath, "User")
    Write-Output "updated user Path: $newPath"
  } else {
    Write-Output "user Path already contains $Prefix"
  }
}

Write-Output "installed gda $Version to $target"
if (-not [string]::IsNullOrEmpty($Project)) {
  Write-Output "project: $Project ($projectSource)"
}

if (-not [string]::IsNullOrEmpty($Project) -and -not $NoPlugin) {
  $pluginZip = Join-Path $cacheDir "addons.zip"
  if ((Test-Path $Archive -PathType Container) -and (Test-Path (Join-Path $Archive "addons.zip") -PathType Leaf)) {
    Copy-Item -Force (Join-Path $Archive "addons.zip") $pluginZip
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
  if (Test-Path $pluginUnpack) { Remove-Item -Recurse -Force $pluginUnpack }
  New-Item -ItemType Directory -Force -Path $pluginUnpack | Out-Null
  Expand-Archive -Path $pluginZip -DestinationPath $pluginUnpack -Force
  $addonSource = Join-Path $pluginUnpack "addons\game-develop-autopilot"
  if (-not (Test-Path (Join-Path $addonSource "game-develop-autopilot.gdextension") -PathType Leaf)) {
    throw "addons.zip did not contain addons/game-develop-autopilot/game-develop-autopilot.gdextension"
  }
  $addonTarget = Join-Path $Project "addons\game-develop-autopilot"
  $id = [guid]::NewGuid().ToString("N")
  $stage = Join-Path (Split-Path $addonTarget -Parent) ".gda-install-$id"
  New-Item -ItemType Directory -Path $stage -Force | Out-Null
  $candidate = Join-Path $stage "plugin"
  try {
    try {
      Copy-Item -Recurse -Force $addonSource $candidate -ErrorAction Stop
      if (-not (Test-Path -LiteralPath (Join-Path $candidate "game-develop-autopilot.gdextension") -PathType Leaf)) {
        throw "missing extension"
      }
    } catch {
      throw "failed to stage plugin; target unchanged: $_"
    }
    $addonBackup = ""
    if (Test-Path -LiteralPath $addonTarget -PathType Container) {
    $addonBackup = Join-Path (Split-Path $addonTarget -Parent) ".game-develop-autopilot.old-$(Get-Date -Format yyyyMMddHHmmss)-$id"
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
  Write-Output "installed plugin to $addonTarget"
} elseif (-not [string]::IsNullOrEmpty($Project)) {
  Write-Output "plugin: skipped (-NoPlugin)"
} else {
  Write-Output "plugin: skipped (no project.godot found; pass -Project <dir>)"
}

if ($Skills -or $SkillsProject) {
  if ($SkillsProject) {
    $skillsDir = Join-Path $Project ".agents\skills"
  } else {
    $skillsDir = Join-Path $HOME ".agents\skills"
  }
  $scriptDir = Split-Path $PSCommandPath -Parent
  $skillsSource = Join-Path (Split-Path $scriptDir -Parent) "skills"
  $unpackedSkills = Join-Path $unpack "skills"
  if ((Test-Path $unpackedSkills -PathType Container) -and (Test-Path (Join-Path $unpackedSkills "gda-bootstrap\SKILL.md") -PathType Leaf)) {
    $skillsSource = $unpackedSkills
  }
  if (-not (Test-Path (Join-Path $skillsSource "gda-bootstrap\SKILL.md") -PathType Leaf)) {
    throw "skill books are not available at $skillsSource; run the installer from a source checkout that contains skills/"
  }
  New-Item -ItemType Directory -Force -Path $skillsDir | Out-Null
  Get-ChildItem -LiteralPath $skillsSource -Directory | ForEach-Object {
    Copy-Item -Recurse -Force $_.FullName $skillsDir
  }
  if (-not (Test-Path (Join-Path $skillsDir "gda-bootstrap\SKILL.md") -PathType Leaf)) {
    throw "skills install did not produce $(Join-Path $skillsDir 'gda-bootstrap\SKILL.md')"
  }
  Write-Output "installed skills to $skillsDir"
} else {
  Write-Output "skills: skipped"
}

Write-Output "next: $target --version"
Write-Output "next: $target commands --format json"
Write-Output "next: $target driver status"
