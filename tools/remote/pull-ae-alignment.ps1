param([string]$Name = 'alignment-ae-a')
$ErrorActionPreference = 'Stop'
$pw = $env:NVREMOTE_AGENT_PW
if (-not $pw) { $pw = [Environment]::GetEnvironmentVariable('NVREMOTE_AGENT_PW', 'User') }
if (-not $pw) { $pw = [Environment]::GetEnvironmentVariable('NVREMOTE_AGENT_PW', 'Machine') }
if (-not $pw) { throw 'Set NVREMOTE_AGENT_PW before running this script.' }
$secure = ConvertTo-SecureString $pw -AsPlainText -Force
$cred = New-Object System.Management.Automation.PSCredential('agent', $secure)
$so = New-PSSessionOption -SkipCACheck -SkipCNCheck -SkipRevocationCheck
$remote = '192.168.0.100'
$local = 'C:\Users\Matt\source\repos\Starry Skies\build'
New-PSDrive -Name S -PSProvider FileSystem -Root '\\DESKTOP-RFT2GBB\AgentStaging' -Credential $cred | Out-Null
$root = 'C:\Users\User\Documents\My Games\Fallout4\F4SE\StarrySkies'
Invoke-Command -ComputerName $remote -Credential $cred -UseSSL -SessionOption $so -ScriptBlock {
    param($sourceRoot, $targetName)
    $dst = "C:\AgentStaging\$targetName"
    New-Item $dst -ItemType Directory -Force | Out-Null
    Get-ChildItem $sourceRoot -File | Select-Object Name, Length, LastWriteTime | Format-Table -AutoSize | Out-String
    Copy-Item "$sourceRoot\alignment-reference.json" "$dst\alignment-reference.json" -Force
    Copy-Item "$sourceRoot\alignment-stars.bmp" "$dst\alignment-stars.bmp" -Force
} -ArgumentList $root, $Name
Copy-Item "S:\$Name\alignment-reference.json" "$local\$Name.json" -Force
Copy-Item "S:\$Name\alignment-stars.bmp" "$local\$Name.bmp" -Force
Remove-PSDrive S
Get-Item "$local\$Name.json", "$local\$Name.bmp" | Select-Object FullName, Length, LastWriteTime | Format-Table -AutoSize | Out-String
