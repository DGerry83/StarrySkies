$ErrorActionPreference = 'Stop'
$pw = $env:NVREMOTE_AGENT_PW
if (-not $pw) { $pw = [Environment]::GetEnvironmentVariable('NVREMOTE_AGENT_PW', 'User') }
if (-not $pw) { $pw = [Environment]::GetEnvironmentVariable('NVREMOTE_AGENT_PW', 'Machine') }
if (-not $pw) { throw 'Set NVREMOTE_AGENT_PW before running this script.' }
$secure = ConvertTo-SecureString $pw -AsPlainText -Force
$cred = New-Object System.Management.Automation.PSCredential('agent', $secure)
$so = New-PSSessionOption -SkipCACheck -SkipCNCheck -SkipRevocationCheck
$remote = '192.168.0.100'
$source = 'C:\Users\Matt\source\repos\Starry Skies\dist\StarrySkies-DEV'
$zip = Join-Path $env:TEMP 'StarrySkies-AE-dev.zip'

Write-Host '=== Package AE development build ==='
if (-not (Test-Path "$source\F4SE\Plugins\StarrySkies.dll")) { throw 'StarrySkies.dll is missing from dist/StarrySkies-DEV.' }
if (Test-Path $zip) { Remove-Item $zip -Force }
Compress-Archive -Path "$source\*" -DestinationPath $zip -CompressionLevel Optimal
$package = Get-Item $zip
$packageHash = (Get-FileHash $zip -Algorithm SHA256).Hash
$dllHash = (Get-FileHash "$source\F4SE\Plugins\StarrySkies.dll" -Algorithm SHA256).Hash
"zip: $($package.FullName) $($package.Length) bytes SHA256=$packageHash"
"dll SHA256=$dllHash"

Write-Host '=== Push package to AgentStaging ==='
New-PSDrive -Name S -PSProvider FileSystem -Root '\\DESKTOP-RFT2GBB\AgentStaging' -Credential $cred | Out-Null
Copy-Item $zip 'S:\StarrySkies-AE-dev.zip' -Force
Remove-PSDrive S

Write-Host '=== Back up and install remote MO2 mod ==='
Invoke-Command -ComputerName $remote -Credential $cred -UseSSL -SessionOption $so -ScriptBlock {
    param($expectedDllHash, $expectedPackageHash)
    $zip = 'C:\AgentStaging\StarrySkies-AE-dev.zip'
    $dest = 'C:\Modding\MO2\mods\StarrySkies-DEV'
    if ((Get-FileHash $zip -Algorithm SHA256).Hash -ne $expectedPackageHash) { throw 'Remote package hash mismatch.' }
    if (Test-Path $dest) {
        $backup = "C:\AgentStaging\starryskies-backup-$(Get-Date -Format yyyyMMdd-HHmmss)"
        Copy-Item $dest $backup -Recurse -Force
        "backup: $backup"
        Remove-Item $dest -Recurse -Force
    }
    New-Item $dest -ItemType Directory -Force | Out-Null
    Expand-Archive $zip -DestinationPath $dest -Force
    $dll = "$dest\F4SE\Plugins\StarrySkies.dll"
    $actualDllHash = (Get-FileHash $dll -Algorithm SHA256).Hash
    if ($actualDllHash -ne $expectedDllHash) { throw "Remote DLL hash mismatch: $actualDllHash" }
    $catalogs = Get-ChildItem "$dest\StarrySkies\Catalogs" -Filter '*.bin' -File |
        Select-Object Name, Length, @{ Name = 'SHA256'; Expression = { (Get-FileHash $_.FullName -Algorithm SHA256).Hash } }
    $fileCount = (Get-ChildItem $dest -Recurse -File).Count
    "installed: $dest ($fileCount files)"
    "remote DLL SHA256=$actualDllHash"
    $catalogs | Format-Table -AutoSize | Out-String
} -ArgumentList $dllHash, $packageHash
