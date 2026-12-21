param(
    [Parameter(Mandatory = $true, Position = 0)]
    [ValidateSet('windows', 'status', 'navigate', 'eval', 'screenshot', 'back', 'forward', 'reload')]
    [string]$Action,

    [Parameter(Position = 1)]
    [string]$Payload = '',

    [int]$TargetPid = 0,

    [string]$Match = ''
)

$ErrorActionPreference = 'Stop'
$rootDir = Join-Path $env:LOCALAPPDATA 'NanamiBrowser'
$bridgesDir = Join-Path $rootDir 'bridges'
$bridgeFile = Join-Path $rootDir 'bridge.json'

function Get-LiveWindows {
    $list = @()
    if (Test-Path $bridgesDir) {
        Get-ChildItem -Path $bridgesDir -Filter 'win-*.json' -ErrorAction SilentlyContinue | ForEach-Object {
            try {
                $obj = Get-Content $_.FullName -Raw | ConvertFrom-Json
                if ($obj.pid -and (Get-Process -Id ([int]$obj.pid) -ErrorAction SilentlyContinue)) {
                    $list += $obj
                }
            } catch {}
        }
    }
    return $list
}

if ($Action -eq 'windows') {
    $wins = Get-LiveWindows
    if ($wins.Count -eq 0 -and (Test-Path $bridgeFile)) {
        $wins = @(Get-Content $bridgeFile -Raw | ConvertFrom-Json)
    }
    $wins | Select-Object pid, port, focused, title, url | ConvertTo-Json -Depth 5
    exit 0
}

$info = $null
if ($TargetPid -gt 0 -or -not [string]::IsNullOrWhiteSpace($Match)) {
    $wins = Get-LiveWindows
    if ($TargetPid -gt 0) {
        $info = $wins | Where-Object { [int]$_.pid -eq $TargetPid } | Select-Object -First 1
    } elseif (-not [string]::IsNullOrWhiteSpace($Match)) {
        $m = $Match.ToLowerInvariant()
        $info = $wins | Where-Object {
            ("$($_.title) $($_.url)").ToLowerInvariant().Contains($m)
        } | Select-Object -First 1
    }
    if (-not $info) {
        Write-Error "No matching Nanami Browser window found (TargetPid=$TargetPid, Match='$Match'). Run 'nanami-ctl.ps1 windows' to list open windows."
        exit 1
    }
} else {
    if (-not (Test-Path $bridgeFile)) {
        $wins = Get-LiveWindows
        if ($wins.Count -gt 0) {
            $info = $wins | Sort-Object -Property @{Expression = { $_.focused }; Descending = $true}, @{Expression = { $_.updatedAt }; Descending = $true} | Select-Object -First 1
        }
    } else {
        $info = Get-Content $bridgeFile -Raw | ConvertFrom-Json
    }
    if (-not $info) {
        Write-Error "Nanami Browser bridge is not running (missing $bridgeFile). Open Nanami Browser and enable 'Allow Antigravity control' in Settings."
        exit 1
    }
}

$uri = "http://$($info.host):$($info.port)/$Action"
$headers = @{ 'X-Nanami-Token' = $info.token }

if ($Action -eq 'status') {
    $res = Invoke-RestMethod -Uri $uri -Method Get -Headers $headers -TimeoutSec 12
    $res | ConvertTo-Json -Depth 6
} else {
    $bytes = [System.Text.Encoding]::UTF8.GetBytes($Payload)
    $res = Invoke-RestMethod -Uri $uri -Method Post -Headers $headers -Body $bytes -ContentType 'text/plain; charset=utf-8' -TimeoutSec 12
    $res | ConvertTo-Json -Depth 6
}
