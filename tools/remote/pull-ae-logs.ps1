$ErrorActionPreference = 'Stop'
$pw = $env:NVREMOTE_AGENT_PW
if (-not $pw) { $pw = [Environment]::GetEnvironmentVariable('NVREMOTE_AGENT_PW', 'User') }
if (-not $pw) { $pw = [Environment]::GetEnvironmentVariable('NVREMOTE_AGENT_PW', 'Machine') }
if (-not $pw) { throw 'Set NVREMOTE_AGENT_PW before running this script.' }
$secure = ConvertTo-SecureString $pw -AsPlainText -Force
$cred = New-Object System.Management.Automation.PSCredential('agent', $secure)
$so = New-PSSessionOption -SkipCACheck -SkipCNCheck -SkipRevocationCheck
$remote = '192.168.0.100'
$local = 'C:\Users\Matt\source\repos\Starry Skies\build\remote-ae-logs'
New-Item $local -ItemType Directory -Force | Out-Null

Invoke-Command -ComputerName $remote -Credential $cred -UseSSL -SessionOption $so -ScriptBlock {
    $dst = 'C:\AgentStaging\ae-logs'
    if (Test-Path $dst) { Remove-Item $dst -Recurse -Force }
    New-Item $dst -ItemType Directory -Force | Out-Null
    $root = 'C:\Users\User\Documents\My Games\Fallout4\F4SE'
    $names = @('f4se.log', 'f4se_loader.log', 'StarrySkies.log', 'DearModdingUI.log', 'AddictolCrashLogger.log')
    foreach ($name in $names) {
        $path = Join-Path $root $name
        if (Test-Path $path) { Copy-Item $path $dst -Force }
    }
    $crashes = Get-ChildItem $root -Filter 'crash-*.log' -File -ErrorAction SilentlyContinue |
        Sort-Object LastWriteTime -Descending | Select-Object -First 2
    foreach ($crash in $crashes) { Copy-Item $crash.FullName $dst -Force }
    Get-ChildItem $dst -File | Select-Object Name, Length, LastWriteTime | Format-Table -AutoSize | Out-String
}

New-PSDrive -Name S -PSProvider FileSystem -Root '\\DESKTOP-RFT2GBB\AgentStaging' -Credential $cred | Out-Null
Copy-Item 'S:\ae-logs\*' $local -Recurse -Force
Remove-PSDrive S
Get-ChildItem $local -File | Select-Object Name, Length, LastWriteTime | Format-Table -AutoSize | Out-String
