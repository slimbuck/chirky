<#
.SYNOPSIS
  Provision and install Chirky on a freshly booted Raspberry Pi OS Trixie Pi.

.EXAMPLE
  .\provision\install.ps1 -PiName chirky-shed
  .\provision\install.ps1 -HostName 192.168.0.42 -PiName chirky-shed -IdentityFile $env:USERPROFILE\.ssh\id_ed25519
#>
[CmdletBinding()]
param(
  [string]$HostName,
  [ValidatePattern('^[A-Za-z0-9](?:[A-Za-z0-9-]{0,61}[A-Za-z0-9])?$')]
  [string]$PiName = "chirky",
  [ValidatePattern('^[a-z_][a-z0-9_-]*$')]
  [string]$User = "retro",
  [ValidatePattern('^(dhcp|[0-9.]+/[0-9]{1,2})$')]
  [string]$Address = "dhcp",
  [ValidatePattern('^[a-z0-9-]+$')]
  [string]$BootGame = "launcher",
  [string]$IdentityFile,
  [string]$KnownHostsFile,
  [switch]$Offline,
  [switch]$SkipNetwork,
  [switch]$NoReboot
)

$ErrorActionPreference = "Stop"
if (-not $HostName) { $HostName = "$PiName.local" }
$projectRoot = Split-Path -Parent $PSScriptRoot
$remoteRoot = "/home/$User/chirky"
$target = "$User@$HostName"
$scpTarget = if ($HostName.Contains(':')) { "$User@[$HostName]" } else { $target }
$sshOptions = @("-o", "BatchMode=yes", "-o", "ConnectTimeout=10")
if ($IdentityFile) { $sshOptions += @("-i", $IdentityFile) }
if ($KnownHostsFile) {
  $sshOptions += @("-o", "UserKnownHostsFile=$KnownHostsFile", "-o", "StrictHostKeyChecking=yes")
} else {
  $sshOptions += @("-o", "StrictHostKeyChecking=accept-new")
}

Write-Host "==> Creating $remoteRoot on $target" -ForegroundColor Cyan
& ssh @sshOptions $target "sudo install -d -o '$User' -g '$User' '$remoteRoot'"
if ($LASTEXITCODE -ne 0) { throw "Could not prepare the remote project directory." }

$sources = @("Makefile", "README.md", "include", "src", "assets", "games", "tools", "deploy", "provision", "config") |
  ForEach-Object { Join-Path $projectRoot $_ }
Write-Host "==> Copying reproducible source and assets" -ForegroundColor Cyan
& scp @sshOptions -r @sources "${scpTarget}:$remoteRoot/"
if ($LASTEXITCODE -ne 0) { throw "Source deployment failed." }

$networkOption = if ($SkipNetwork) { " --skip-network" } else { "" }
$offlineOption = if ($Offline) { " --offline" } else { "" }
$remoteCommand = "cd '$remoteRoot' && sudo sh provision/provision-pi.sh --user '$User' --hostname '$PiName' --address '$Address' --boot-game '$BootGame'$networkOption && sudo sh provision/install-chirky.sh --user '$User'$offlineOption"
Write-Host "==> Applying Trixie/RGBerry configuration and building Chirky" -ForegroundColor Cyan
& ssh @sshOptions $target $remoteCommand
if ($LASTEXITCODE -ne 0) { throw "Remote provisioning or installation failed." }

if ($NoReboot) {
  Write-Host "Installed successfully. Reboot the Pi before testing SCART output." -ForegroundColor Yellow
} else {
  Write-Host "==> Rebooting; reconnect at $PiName.local (or its router-assigned IP); boot target: $BootGame" -ForegroundColor Cyan
  & ssh @sshOptions $target "sudo systemctl reboot" | Out-Null
}
