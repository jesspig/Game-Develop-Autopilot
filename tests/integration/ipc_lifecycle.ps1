param([Parameter(Mandatory)][string]$Godot, [Parameter(Mandatory)][string]$Project, [Parameter(Mandatory)][string]$OutputRoot)
$ErrorActionPreference = 'Stop'
$out = (New-Item -ItemType Directory $OutputRoot).FullName
$Project = (Resolve-Path $Project).Path
function Read-FrameBytes($Stream, [int]$Count) {
    $buffer = [byte[]]::new($Count)
    $offset = 0
    while ($offset -lt $Count) {
        $read = $Stream.Read($buffer, $offset, $Count - $offset)
        if ($read -le 0) { throw "Unexpected end of IPC frame stream" }
        $offset += $read
    }
    return $buffer
}
function Send-Frame($Stream, [string]$Text) {
    $data = [Text.Encoding]::UTF8.GetBytes($Text)
    $Stream.Write([BitConverter]::GetBytes([Net.IPAddress]::HostToNetworkOrder($data.Length)))
    $Stream.Write($data)
    $header = Read-FrameBytes $Stream 4
    $size = [Net.IPAddress]::NetworkToHostOrder([BitConverter]::ToInt32($header, 0))
    if ($size -lt 1 -or $size -gt 16777216) { throw "Invalid response length" }
    $reply = Read-FrameBytes $Stream $size
    [Text.Encoding]::UTF8.GetString($reply) | ConvertFrom-Json
}
$envs = @{ GDA_FORCE_HEADLESS = "1" }
foreach ($name in 'GDA_HOME', 'APPDATA', 'LOCALAPPDATA') {
    $envs[$name] = (New-Item -ItemType Directory "$out/$name").FullName
}
foreach ($cycle in 1, 2) {
    $argsList = '--headless --editor --path "{0}" --log-file "{1}/{2}.log" --quit-after 240 --max-fps 60' -f $Project, $out, $cycle
    $savedEnv = @{}
    foreach ($name in $envs.Keys) {
        $savedEnv[$name] = [Environment]::GetEnvironmentVariable($name)
        [Environment]::SetEnvironmentVariable($name, $envs[$name])
    }
    try {
        $child = Start-Process $Godot -ArgumentList $argsList -PassThru
    } finally {
        foreach ($name in $savedEnv.Keys) {
            [Environment]::SetEnvironmentVariable($name, $savedEnv[$name])
        }
    }
    $client = [Net.Sockets.TcpClient]::new()
    try {
        $record = $null
        $instancesDir = "$Project/.gda/instances"
        $limit = [DateTime]::UtcNow.AddSeconds(60)
        while (!$record -and !$child.HasExited -and [DateTime]::UtcNow -lt $limit) {
            Start-Sleep -Milliseconds 100
            if (!(Test-Path $instancesDir)) { continue }
            $record = Get-ChildItem $instancesDir -Recurse -Force -Filter "*.json" | ForEach-Object {
                $entry = Get-Content -Raw $_.FullName | ConvertFrom-Json
                if ($entry.pid -eq $child.Id -and $entry.endpoints.ipc) { $entry }
            }
        }
        if (!$record -or (Resolve-Path $record.project_path).Path -ne $Project) { throw "Missing editor registration" }
        $ipc = $record.endpoints.ipc
        $client.Connect([Net.IPAddress]::Loopback, $ipc.port)
        $stream = $client.GetStream()
        $stream.ReadTimeout = 15000
        $auth = Send-Frame $stream (@{ v=1; id='start'; kind='auth'; gda_token=$ipc.token } | ConvertTo-Json -Compress)
        if ($auth.status -ne 'ok') { throw "Authentication failed" }
        foreach ($frame in '{', '{}', '{"v":1,"v":2}') {
            $errorReply = Send-Frame $stream $frame
            Write-Output "$cycle $($errorReply.id) $($errorReply.status) $($errorReply.error_message)"
            if ($errorReply.status -ne 'error' -or $errorReply.id -ne 'gcp-protocol-error' -or
                $errorReply.error -ne 9 -or $errorReply.instance_id -ne $record.instance_id) { throw "Bad protocol error response" }
        }
        $hello = @{ v=1; kind='request'; method='hello'; id='check'; instance_id=$record.instance_id; params=@(); deadline_ms=30000;
            trace=@{ traceparent='00-123456789abcdef0123456789abcdef0-123456789abcdef0-01' } }
        $reply = Send-Frame $stream ($hello | ConvertTo-Json -Depth 4 -Compress)
        Write-Output "$cycle $($reply.request_id) $($reply.status) $($reply.error_message)"
        if ($reply.request_id -ne 'check' -or $reply.status -ne 'ok') { throw "Valid request failed" }
        $child.WaitForExit()
        if ($child.ExitCode -ne 0 -or $stream.ReadByte() -ne -1) { throw "Unexpected shutdown or late response" }
        Write-Output "$cycle closed; no pending replies"
    } finally {
        $client.Dispose()
        $child.WaitForExit()
        Write-Output "exit $($child.ExitCode)"
    }
}
