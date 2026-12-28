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
    $root = 'C:\Modding\MO2\mods\Address Library\F4SE\Plugins'
    $ids = @(2704428, 2704429, 2666735, 95228, 566311)
    $results = @()
    $files = Get-ChildItem $root -Filter 'version-*.bin' -File -ErrorAction Stop
    foreach ($file in $files) {
        $stream = [IO.File]::OpenRead($file.FullName)
        try {
            $reader = New-Object IO.BinaryReader($stream)
            $count = $reader.ReadUInt64()
            for ($i = 0; $i -lt $count; ++$i) {
                $id = $reader.ReadUInt64()
                $offset = $reader.ReadUInt64()
                if ($ids -contains $id) {
                    $results += [PSCustomObject]@{ File = $file.Name; Id = $id; Rva = ('0x{0:X}' -f $offset) }
                }
            }
        } finally {
            $stream.Dispose()
        }
    }
    $results | Format-Table -AutoSize | Out-String
}
