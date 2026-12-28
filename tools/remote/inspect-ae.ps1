$ErrorActionPreference = 'Stop'
if (-not $env:NVREMOTE_AGENT_PW) { throw 'Set NVREMOTE_AGENT_PW before running this script.' }
$secure = ConvertTo-SecureString $env:NVREMOTE_AGENT_PW -AsPlainText -Force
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
    '=== F4SE logs ==='
    $logRoots = @('C:\Users\User\Documents\My Games\Fallout4\F4SE', 'C:\Users\agent\Documents\My Games\Fallout4\F4SE')
    foreach ($root in $logRoots) {
        if (Test-Path $root) {
            Get-ChildItem $root -File -ErrorAction SilentlyContinue |
                Select-Object FullName, Length, LastWriteTime | Format-Table -AutoSize | Out-String
        }
    }
}
