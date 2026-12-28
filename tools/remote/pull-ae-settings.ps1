$ErrorActionPreference = 'Stop'
$pw = $env:NVREMOTE_AGENT_PW
if (-not $pw) { $pw = [Environment]::GetEnvironmentVariable('NVREMOTE_AGENT_PW', 'User') }
if (-not $pw) { $pw = [Environment]::GetEnvironmentVariable('NVREMOTE_AGENT_PW', 'Machine') }
if (-not $pw) { throw 'Set NVREMOTE_AGENT_PW before running this script.' }
$secure = ConvertTo-SecureString $pw -AsPlainText -Force
$cred = New-Object System.Management.Automation.PSCredential('agent', $secure)
$so = New-PSSessionOption -SkipCACheck -SkipCNCheck -SkipRevocationCheck
$remote = '192.168.0.100'
$local = 'C:\Users\Matt\source\repos\Starry Skies\build\remote-ae-settings'
New-Item $local -ItemType Directory -Force | Out-Null

Invoke-Command -ComputerName $remote -Credential $cred -UseSSL -SessionOption $so -ScriptBlock {
    $dst = 'C:\AgentStaging\ae-settings'
    if (Test-Path $dst) { Remove-Item $dst -Recurse -Force }
    New-Item $dst -ItemType Directory -Force | Out-Null
    $root = 'C:\Users\User\Documents\My Games\Fallout4\F4SE\StarrySkies'
    if (Test-Path $root) {
        Copy-Item "$root\settings.json" $dst -Force
        if (Test-Path "$root\Catalogs") {
            Get-ChildItem "$root\Catalogs" -File -ErrorAction SilentlyContinue |
                Select-Object -First 12 Name, Length, LastWriteTime | Format-Table -AutoSize | Out-String
        }
    }
}

New-PSDrive -Name S -PSProvider FileSystem -Root '\\DESKTOP-RFT2GBB\AgentStaging' -Credential $cred | Out-Null
Copy-Item 'S:\ae-settings\*' $local -Recurse -Force
Remove-PSDrive S
Get-ChildItem $local -File | Select-Object Name, Length, LastWriteTime | Format-Table -AutoSize | Out-String
