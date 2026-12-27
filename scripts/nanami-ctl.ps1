param(
    [Parameter(Mandatory = $true, Position = 0)]
    [ValidateSet(
        'windows', 'new-window', 'focus', 'close', 'bounds',
        'status', 'navigate', 'home', 'back', 'forward', 'reload',
        'eval', 'screenshot', 'find',
        'settings', 'set-settings', 'search-engines', 'dynamic-search',
        'update-filters', 'scripts', 'script-toggle',
        'history', 'clear-history', 'bookmarks', 'bookmark-add', 'bookmark-delete',
        'downloads', 'download-start', 'download-action', 'raw'
    )]
    [string]$Action,

    [Parameter(Position = 1)]
    [string]$Payload = '',

    [int]$TargetPid = 0,

    [string]$Match = '',

    [int]$Limit = 0,

    [string]$Query = '',

    [string]$Endpoint = '',

    [ValidateSet('Get', 'Post')]
    [string]$Method = 'Get',

    [switch]$NoWait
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

function Invoke-NanamiBridge {
    param(
        $BridgeInfo,
        [string]$HttpMethod,
        [string]$PathWithQuery,
        [string]$BodyText = ''
    )
    $cleanPath = if ($PathWithQuery.StartsWith('/')) { $PathWithQuery } else { '/' + $PathWithQuery }
    $uri = "http://$($BridgeInfo.host):$($BridgeInfo.port)$cleanPath"
    $headers = @{ 'X-Nanami-Token' = $BridgeInfo.token }
    if ($HttpMethod -eq 'Get') {
        return Invoke-RestMethod -Uri $uri -Method Get -Headers $headers -TimeoutSec 15
    }
    $bytes = [System.Text.Encoding]::UTF8.GetBytes($BodyText)
    $ctype = if ($BodyText.TrimStart().StartsWith('{')) { 'application/json; charset=utf-8' } else { 'text/plain; charset=utf-8' }
    return Invoke-RestMethod -Uri $uri -Method Post -Headers $headers -Body $bytes -ContentType $ctype -TimeoutSec 15
}

if ($Action -eq 'windows') {
    $wins = Get-LiveWindows
    if ($wins.Count -eq 0 -and (Test-Path $bridgeFile)) {
        try {
            $b = Get-Content $bridgeFile -Raw | ConvertFrom-Json
            if ($b.pid -and (Get-Process -Id ([int]$b.pid) -ErrorAction SilentlyContinue)) {
                $wins = @($b)
            }
        } catch {}
    }
    $wins | Select-Object pid, port, focused, title, url | ConvertTo-Json -Depth 6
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
    $wins = Get-LiveWindows
    if (Test-Path $bridgeFile) {
        try {
            $cand = Get-Content $bridgeFile -Raw | ConvertFrom-Json
            if ($cand.pid -and (Get-Process -Id ([int]$cand.pid) -ErrorAction SilentlyContinue)) {
                $info = $cand
            }
        } catch {}
    }
    if (-not $info -and $wins.Count -gt 0) {
        $info = $wins | Sort-Object -Property @{Expression = { $_.focused }; Descending = $true}, @{Expression = { $_.updatedAt }; Descending = $true} | Select-Object -First 1
    }
    if (-not $info) {
        Write-Error "Nanami Browser bridge is not running (no live window in $bridgesDir). Open Nanami Browser and enable 'Allow Antigravity control' in Settings."
        exit 1
    }
}

function Build-QueryString {
    param([int]$Lim, [string]$QText)
    $parts = @()
    if ($Lim -gt 0) { $parts += "limit=$Lim" }
    if (-not [string]::IsNullOrWhiteSpace($QText)) {
        $parts += "q=$([System.Uri]::EscapeDataString($QText))"
    }
    if ($parts.Count -eq 0) { return '' }
    return '?' + ($parts -join '&')
}

switch ($Action) {
    'status' {
        $res = Invoke-NanamiBridge -BridgeInfo $info -HttpMethod Get -PathWithQuery '/status'
    }
    'navigate' {
        $res = Invoke-NanamiBridge -BridgeInfo $info -HttpMethod Post -PathWithQuery '/navigate' -BodyText $Payload
    }
    'home' {
        $res = Invoke-NanamiBridge -BridgeInfo $info -HttpMethod Post -PathWithQuery '/home'
    }
    'back' {
        $res = Invoke-NanamiBridge -BridgeInfo $info -HttpMethod Post -PathWithQuery '/back'
    }
    'forward' {
        $res = Invoke-NanamiBridge -BridgeInfo $info -HttpMethod Post -PathWithQuery '/forward'
    }
    'reload' {
        $res = Invoke-NanamiBridge -BridgeInfo $info -HttpMethod Post -PathWithQuery '/reload'
    }
    'eval' {
        $res = Invoke-NanamiBridge -BridgeInfo $info -HttpMethod Post -PathWithQuery '/eval' -BodyText $Payload
    }
    'screenshot' {
        $res = Invoke-NanamiBridge -BridgeInfo $info -HttpMethod Get -PathWithQuery '/screenshot'
    }
    'find' {
        $res = Invoke-NanamiBridge -BridgeInfo $info -HttpMethod Post -PathWithQuery '/find' -BodyText $Payload
    }
    'new-window' {
        $res = Invoke-NanamiBridge -BridgeInfo $info -HttpMethod Post -PathWithQuery '/window/new' -BodyText $Payload
        if (-not $NoWait -and $res.ok -and $res.pid) {
            $newPid = [int]$res.pid
            $newFile = Join-Path $bridgesDir ("win-$newPid.json")
            $deadline = (Get-Date).AddSeconds(8)
            $readyObj = $null
            while ((Get-Date) -lt $deadline) {
                if (Test-Path $newFile) {
                    try {
                        $cand = Get-Content $newFile -Raw | ConvertFrom-Json
                        if ($cand.port) {
                            $readyObj = $cand
                            break
                        }
                    } catch {}
                }
                Start-Sleep -Milliseconds 200
            }
            if ($readyObj) {
                $res = [PSCustomObject]@{
                    ok      = $true
                    pid     = $newPid
                    ready   = $true
                    port    = $readyObj.port
                    focused = $readyObj.focused
                    title   = $readyObj.title
                    url     = if ($readyObj.url) { $readyObj.url } else { $res.url }
                }
            } else {
                $res = [PSCustomObject]@{
                    ok    = $true
                    pid   = $newPid
                    ready = $false
                    url   = $res.url
                }
            }
        }
    }
    'focus' {
        $res = Invoke-NanamiBridge -BridgeInfo $info -HttpMethod Post -PathWithQuery '/window/focus'
    }
    'close' {
        $res = Invoke-NanamiBridge -BridgeInfo $info -HttpMethod Post -PathWithQuery '/window/close'
    }
    'bounds' {
        $res = Invoke-NanamiBridge -BridgeInfo $info -HttpMethod Post -PathWithQuery '/window/bounds' -BodyText $Payload
    }
    'settings' {
        $res = Invoke-NanamiBridge -BridgeInfo $info -HttpMethod Get -PathWithQuery '/settings'
    }
    'set-settings' {
        $res = Invoke-NanamiBridge -BridgeInfo $info -HttpMethod Post -PathWithQuery '/settings' -BodyText $Payload
    }
    'search-engines' {
        $res = Invoke-NanamiBridge -BridgeInfo $info -HttpMethod Post -PathWithQuery '/search-engines' -BodyText $Payload
    }
    'dynamic-search' {
        $res = Invoke-NanamiBridge -BridgeInfo $info -HttpMethod Post -PathWithQuery '/dynamic-search' -BodyText $Payload
    }
    'update-filters' {
        $res = Invoke-NanamiBridge -BridgeInfo $info -HttpMethod Post -PathWithQuery '/shield/update-filters'
    }
    'scripts' {
        $res = Invoke-NanamiBridge -BridgeInfo $info -HttpMethod Get -PathWithQuery '/scripts'
    }
    'script-toggle' {
        $res = Invoke-NanamiBridge -BridgeInfo $info -HttpMethod Post -PathWithQuery '/scripts/toggle' -BodyText $Payload
    }
    'history' {
        $qText = if (-not [string]::IsNullOrWhiteSpace($Query)) { $Query } else { $Payload }
        $qs = Build-QueryString -Lim $Limit -QText $qText
        $res = Invoke-NanamiBridge -BridgeInfo $info -HttpMethod Get -PathWithQuery ("/history$qs")
    }
    'clear-history' {
        $res = Invoke-NanamiBridge -BridgeInfo $info -HttpMethod Post -PathWithQuery '/history/clear'
    }
    'bookmarks' {
        $qText = if (-not [string]::IsNullOrWhiteSpace($Query)) { $Query } else { $Payload }
        $qs = Build-QueryString -Lim $Limit -QText $qText
        $res = Invoke-NanamiBridge -BridgeInfo $info -HttpMethod Get -PathWithQuery ("/bookmarks$qs")
    }
    'bookmark-add' {
        $body = $Payload
        if ([string]::IsNullOrWhiteSpace($body)) {
            $body = '{"action":"add"}'
        } elseif (-not $body.TrimStart().StartsWith('{')) {
            $body = (@{ action = 'add'; url = $body } | ConvertTo-Json -Compress)
        }
        $res = Invoke-NanamiBridge -BridgeInfo $info -HttpMethod Post -PathWithQuery '/bookmarks' -BodyText $body
    }
    'bookmark-delete' {
        $body = $Payload
        if ([string]::IsNullOrWhiteSpace($body)) {
            $body = '{"action":"delete"}'
        } elseif (-not $body.TrimStart().StartsWith('{')) {
            $body = (@{ action = 'delete'; url = $body } | ConvertTo-Json -Compress)
        }
        $res = Invoke-NanamiBridge -BridgeInfo $info -HttpMethod Post -PathWithQuery '/bookmarks' -BodyText $body
    }
    'downloads' {
        $res = Invoke-NanamiBridge -BridgeInfo $info -HttpMethod Get -PathWithQuery '/downloads'
    }
    'download-start' {
        $body = $Payload
        if (-not [string]::IsNullOrWhiteSpace($body) -and -not $body.TrimStart().StartsWith('{')) {
            if ($body.StartsWith('magnet:', [System.StringComparison]::OrdinalIgnoreCase) -or $body.EndsWith('.torrent', [System.StringComparison]::OrdinalIgnoreCase)) {
                $body = (@{ torrent = $body } | ConvertTo-Json -Compress)
            } else {
                $body = (@{ url = $body } | ConvertTo-Json -Compress)
            }
        }
        $res = Invoke-NanamiBridge -BridgeInfo $info -HttpMethod Post -PathWithQuery '/downloads/start' -BodyText $body
    }
    'download-action' {
        $res = Invoke-NanamiBridge -BridgeInfo $info -HttpMethod Post -PathWithQuery '/downloads/action' -BodyText $Payload
    }
    'raw' {
        if ([string]::IsNullOrWhiteSpace($Endpoint)) {
            Write-Error "Action 'raw' requires -Endpoint (e.g. -Endpoint '/status')."
            exit 1
        }
        $res = Invoke-NanamiBridge -BridgeInfo $info -HttpMethod $Method -PathWithQuery $Endpoint -BodyText $Payload
    }
}

$res | ConvertTo-Json -Depth 10
