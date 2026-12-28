$ErrorActionPreference = 'Stop'
$pw = $env:NVREMOTE_AGENT_PW
if (-not $pw) { $pw = [Environment]::GetEnvironmentVariable('NVREMOTE_AGENT_PW', 'User') }
if (-not $pw) { $pw = [Environment]::GetEnvironmentVariable('NVREMOTE_AGENT_PW', 'Machine') }
if (-not $pw) { throw 'Set NVREMOTE_AGENT_PW before running this script.' }
$secure = ConvertTo-SecureString $pw -AsPlainText -Force
$cred = New-Object System.Management.Automation.PSCredential('agent', $secure)
$so = New-PSSessionOption -SkipCACheck -SkipCNCheck -SkipRevocationCheck
$remote = '192.168.0.100'

Invoke-Command -ComputerName $remote -Credential $cred -UseSSL -SessionOption $so -ScriptBlock {
    '=== Identity ==='
    hostname
    $PSVersionTable.PSVersion.ToString()
    '=== Candidate game/mod roots ==='
    $paths = @(
        'C:\Games',
        'C:\Program Files (x86)\Steam\steamapps\common',
        'C:\Modding',
        'C:\Mod Organizer',
        'C:\Users\User\Documents\My Games\Fallout4',
        'C:\Users\agent\Documents\My Games\Fallout4'
    )
    foreach ($path in $paths) {
        if (Test-Path $path) {
            "FOUND: $path"
            Get-ChildItem $path -Force -ErrorAction SilentlyContinue |
                Select-Object Name, FullName, PSIsContainer | Format-Table -AutoSize | Out-String
        }
    }
    '=== Fallout executables in candidate roots ==='
    $roots = @('C:\Games', 'C:\Program Files (x86)\Steam\steamapps\common')
    foreach ($root in $roots) {
        if (Test-Path $root) {
            Get-ChildItem $root -Filter Fallout4.exe -Recurse -File -ErrorAction SilentlyContinue |
                ForEach-Object {
                    $version = [Diagnostics.FileVersionInfo]::GetVersionInfo($_.FullName)
                    [PSCustomObject]@{ FullName = $_.FullName; ProductVersion = $version.ProductVersion; FileVersion = $version.FileVersion; Length = $_.Length }
                } | Format-List | Out-String
        }
    }
    '=== MO2 mods ==='
    $modRoot = 'C:\Modding\MO2\mods'
    if (Test-Path $modRoot) {
        Get-ChildItem $modRoot -Directory -Force -ErrorAction SilentlyContinue |
            Select-Object Name, FullName | Format-Table -AutoSize | Out-String
    }
    '=== Game F4SE plugins and Address Library ==='
    $pluginRoot = 'C:\Program Files (x86)\Steam\steamapps\common\Fallout 4\Data\F4SE\Plugins'
    if (Test-Path $pluginRoot) {
        Get-ChildItem $pluginRoot -File -ErrorAction SilentlyContinue |
            Select-Object Name, Length, LastWriteTime | Format-Table -AutoSize | Out-String
    }
    '=== Recent saves ==='
    $saveRoot = 'C:\Users\User\Documents\My Games\Fallout4\Saves'
    if (Test-Path $saveRoot) {
        Get-ChildItem $saveRoot -File -ErrorAction SilentlyContinue |
            Sort-Object LastWriteTime -Descending | Select-Object -First 8 Name, Length, LastWriteTime |
            Format-Table -AutoSize | Out-String
    }
    '=== F4SE logs ==='
    $logRoots = @('C:\Users\User\Documents\My Games\Fallout4\F4SE', 'C:\Users\agent\Documents\My Games\Fallout4\F4SE')
    foreach ($root in $logRoots) {
        if (Test-Path $root) {
            Get-ChildItem $root -File -ErrorAction SilentlyContinue |
                Select-Object FullName, Length, LastWriteTime | Format-Table -AutoSize | Out-String
        }
    }
}
