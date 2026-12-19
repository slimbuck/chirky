# Exercise installer targeting without opening SSH or changing a Pi.
$ErrorActionPreference = 'Stop'
$installer = Join-Path $PSScriptRoot '../provision/install.ps1'
$script:commands = [System.Collections.Generic.List[object]]::new()
function ssh { $commands.Add(@('ssh') + $args); $global:LASTEXITCODE = 0 }
function scp { $commands.Add(@('scp') + $args); $global:LASTEXITCODE = 0 }
function Assert-True($condition, $message) { if (-not $condition) { throw $message } }

& $installer -NoReboot
Assert-True ($script:commands[0] -contains 'retro@chirky.local') 'Default target must be chirky.local'
$remote = ($script:commands | Where-Object { $_[0] -eq 'ssh' })[-1][-1]
Assert-True ($remote.Contains("--address 'dhcp'")) 'Default Ethernet must use DHCP'

$script:commands.Clear()
& $installer -PiName chirky-shed
Assert-True ($script:commands[0] -contains 'retro@chirky-shed.local') 'Unique PiName must select its own host'
Assert-True ($script:commands[-1][-1] -eq 'sudo systemctl reboot') 'Normal install should reboot'

$script:commands.Clear()
& $installer -HostName 'fe80::1234%15' -PiName chirky-lounge -SkipNetwork -NoReboot
Assert-True ($script:commands[0] -contains 'retro@fe80::1234%15') 'Recovery SSH target must be preserved'
$copy = $script:commands | Where-Object { $_[0] -eq 'scp' }
Assert-True ($copy[-1] -eq 'retro@[fe80::1234%15]:/home/retro/chirky/') 'SCP must bracket IPv6 addresses'
$remote = ($script:commands | Where-Object { $_[0] -eq 'ssh' })[-1][-1]
Assert-True ($remote.Contains("--hostname 'chirky-lounge'")) 'Configured name differs from recovery address'
Assert-True ($remote.Contains('--skip-network')) 'Preserve-network option must reach the Pi'
Assert-True (-not ($script:commands | Where-Object { $_[-1] -eq 'sudo systemctl reboot' })) 'NoReboot must not reboot'

Write-Host 'Provisioning installer: default/unique hostnames, DHCP, recovery IPv6 and SkipNetwork passed.'
