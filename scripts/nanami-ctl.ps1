param(
    [Parameter(Mandatory = $true, Position = 0)]
    [ValidateSet('status', 'navigate', 'eval', 'screenshot', 'back', 'forward', 'reload')]
    [string]$Action,

    [Parameter(Position = 1)]
    [string]$Payload = ''
)

$ErrorActionPreference = 'Stop'
$bridgeFile = Join-Path $env:LOCALAPPDATA 'NanamiBrowser\bridge.json'
if (-not (Test-Path $bridgeFile)) {
    Write-Error "Nanami Browser bridge is not running (missing $bridgeFile). Open Nanami Browser and enable 'Allow Antigravity control' in Settings."
    exit 1
}

$info = Get-Content $bridgeFile -Raw | ConvertFrom-Json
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
