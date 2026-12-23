# Installing and finding a Chirky Pi

Use **Raspberry Pi OS Lite (64-bit), Trixie (Debian 13)** with Raspberry Pi
Imager. This is the tested OS for the Pi 3B+ and RGBerry SCART hardware; the
installer checks for Trixie. These scripts configure 320×240p60 CRT output,
GPIO18/19 audio, permissions, SSH and automatic console startup.

The defaults are user `retro`, hostname `chirky`, **DHCP on Ethernet and
Wi-Fi**, and access through **`chirky.local`**. A router supplies the IP address;
Avahi advertises the hostname through mDNS on the local network. A direct cable
to a laptop without DHCP/internet sharing is not the normal setup. Connect the
Pi to a router or switch on the same LAN as the development computer.

Chirky boots and plays without a network or workshop. Network access is for
installation, updates, remote administration and optional game services.

## 1. Flash and prepare the card

On Windows, have Python 3, OpenSSH (`ssh`, `scp`), PowerShell and an SSH key
available. If you do not already have a key, run `ssh-keygen -t ed25519` and
keep the private key on your computer. The scripts expect key-based SSH and
noninteractive sudo; an encrypted key needs to be loaded into your SSH agent.

Flash Raspberry Pi OS Lite 64-bit Trixie using Imager's OS customisation.
The mounted boot partition must contain `config.txt`, `user-data` and
`network-config`. Replace `E:` below with the actual boot drive. Run these
commands from the repository root **before the card's first boot**.

For Ethernet with DHCP:

```powershell
py -3 provision/configure_card.py --drive E: --ssh-key $env:USERPROFILE\.ssh\id_ed25519.pub
```

For Wi-Fi as well as Ethernet fallback:

```powershell
py -3 provision/configure_card.py --drive E: --ssh-key $env:USERPROFILE\.ssh\id_ed25519.pub --wifi-ssid "Shed Wi-Fi" --wifi-country GB
```

Use the country where the Pi will operate. The script prompts privately for
the Wi-Fi password and writes it to the card's `network-config`; do not commit
that file. This path supports a normal personal Wi-Fi passphrase/PSK, not
enterprise login or captive portals. Both interfaces use DHCP, and unavailable
interfaces are optional at boot. Wi-Fi settings are saved for reconnection.

By default the script replaces Imager's user/network settings with the stated
Chirky settings. It creates `retro` with SSH-key authentication, the hardware
groups (`gpio` among them: the console moves sound between the television and
the Pi's socket) and passwordless sudo, and configures the RGBerry display/audio.
`--no-ssh-key` preserves only Imager's user-data, not network-config.

If you already configured Wi-Fi, country, hostname, user `retro`, and SSH
public-key access in Imager, preserve **both** its configuration files:

```powershell
py -3 provision/configure_card.py --drive E: --keep-imager-config
```

This changes only display/audio configuration; the hostname and login remain
whatever you chose in Imager. Imager normally uses DHCP. Confirm your chosen
user can run `sudo -n true` before installing. Do not combine preservation
with network overrides. The OS's [cloud-init networking documentation](https://www.raspberrypi.com/news/cloud-init-on-raspberry-pi-os/)
explains these first-boot files; editing them after first boot is not a network
recovery mechanism.

Eject the card and boot the Pi. Allow first-boot setup to finish, then connect:

```powershell
ssh -i $env:USERPROFILE\.ssh\id_ed25519 retro@chirky.local
```

If `.local` is unavailable before installation, find the Pi's DHCP lease in
the router's connected-device list and use that address temporarily.

## 2. Install the software

The Pi needs internet access for the initial package installation:

```powershell
.\provision\install.ps1 -IdentityFile $env:USERPROFILE\.ssh\id_ed25519
```

The installer connects to `chirky.local`, copies the project, validates
Trixie, saves Ethernet DHCP settings, installs dependencies (including Avahi
for mDNS and the Wi-Fi setup tools), builds the host and games, enables
`chirky.service`, and reboots. Existing Wi-Fi profiles are preserved.
Ethernet settings are saved without reconnecting the interface during SSH;
they take effect at reboot or reconnection.

If using a temporary IP, pass `-HostName 192.168.0.42`. `-HostName` is where
to connect **now**; `-PiName` is the hostname to configure. The default
connection target is `<PiName>.local`.

Useful options:

- `-NoReboot`: finish installation without rebooting; reboot later to apply
  display and saved Ethernet changes.
- `-SkipNetwork`: leave Ethernet settings unchanged, including an existing
  static address. Wi-Fi profiles are always left alone by this installer.
- `-Offline`: skip package downloads on a previously prepared Pi. Required
  tools, including `avahi-daemon` and `raspi-config`, must already be installed.
- `-BootGame phosphor-run`: boot into a game instead of the launcher.
- `-Address 192.168.137.2/24`: explicitly opt into the old static Ethernet
  setup. This has no Ethernet gateway/DNS configured and is intended for an
  isolated development link. Card preparation has the matching `--address`
  option; neither is the default.

## Multiple Pis

Give each Pi a unique hostname before first boot. For example:

```powershell
py -3 provision/configure_card.py --drive E: --hostname chirky-shed --wifi-ssid "Shed Wi-Fi" --wifi-country GB
.\provision\install.ps1 -PiName chirky-shed -IdentityFile $env:USERPROFILE\.ssh\id_ed25519
```

Use `chirky-lounge` for another Pi and keep passing that Pi's `-PiName` on
later full installs. They become `chirky-shed.local` and `chirky-lounge.local`.
Do not rely on automatic name-conflict suffixes. Each Pi has its own SSH host
identity; the same development-computer public key can be authorised on each.

The workshop lists every Pi you give it and acts on the one selected in its
**Devices** table. Put each Pi and your key in the gitignored
`workshop/config.local.json`, preserving any other local options you need:

```json
{
  "devices": [
    { "name": "chirky-shed", "host": "chirky-shed.local", "identityFile": "C:/Users/YOUR_USER/.ssh/id_ed25519" },
    { "name": "chirky-lounge", "host": "chirky-lounge.local", "identityFile": "C:/Users/YOUR_USER/.ssh/id_ed25519" }
  ]
}
```

Restart `node workshop/server.js` after editing. The workshop does not scan
the network for Pis, and the console has no Network screen. The checked-in
default remains one Pi at `chirky.local`.

### Using workshops on several computers

Each computer can run its own repository checkout and local workshop. Give
each computer its own SSH key, add its public key to the Pi user's
`~/.ssh/authorized_keys` through an already authorised connection, and list
the same Pi hostnames in that computer's `workshop/config.local.json` with its
own private-key path. Test `ssh retro@chirky-shed.local` from each computer first.
Wi-Fi and wired computers can both connect if the router puts them on the
same LAN without client isolation. The workshop binds to `127.0.0.1`, so
open `http://127.0.0.1:3030/` on the computer running that workshop.

These workshops have separate working trees but control the same Pi. They
do not coordinate ownership, launches, configuration writes or deployments.
Have only one person/agent deploy or change console state at a time; another
workshop's restart or install can interrupt play and replace the deployed
source/assets. Keep checkouts in sync through Git. Do not expose the workshop
publicly to solve multi-computer access; SSH and a local workshop are enough.

## Add or change Wi-Fi on an installed Pi

Keep Ethernet connected to the router while changing Wi-Fi. SSH into the Pi
with a terminal (`ssh -t` when running a command directly), then run:

```sh
cd /home/retro/chirky
sudo sh provision/setup-wifi.sh GB "Shed Wi-Fi"
```

The helper sets the WLAN country, enables the radio, prompts for the password
using NetworkManager's `--ask`, and saves automatic connection with DHCP.
It prints the Wi-Fi addresses. Connect from a **second SSH session to the
Wi-Fi IP shown**, then unplug Ethernet and check `chirky.local` again. Finally
reboot and verify reconnection. Changing an active Wi-Fi connection over Wi-Fi
can disconnect SSH; wired access is the recovery path.

For a hidden network, after setting the country and enabling Wi-Fi, use
`sudo nmcli --ask device wifi connect "Wi-Fi name" ifname wlan0 hidden yes`.
For other authentication types, use `sudo nmtui` or the
[Raspberry Pi networking guide](https://www.raspberrypi.com/documentation/computers/configuration.html).
Saved profiles can be inspected with `nmcli connection show`; avoid deleting
the connection through which you are currently administering the Pi.

## Finding the Pi after a network change

1. Put the computer and Pi on the same normal LAN. Try
   `ssh retro@chirky.local` (or the unique hostname you assigned). DHCP address
   changes do not require changing that name.
2. If the Wi-Fi name/password changed, plug the Pi into the **router or its
   switch** using Ethernet. With this setup it obtains a DHCP address; connect
   by hostname and run the Wi-Fi helper again. A bare laptop-to-Pi cable does
   not supply DHCP automatically.
3. If `.local` does not resolve, look for the hostname in your router's DHCP
   leases/connected devices and SSH to that IP. Guest networks, client
   isolation, VLANs, VPNs and multicast filtering can prevent local discovery
   or SSH. mDNS is local-link discovery, not internet or cross-subnet discovery.
   A router DHCP reservation is an optional way to keep an address predictable
   without hard-coding it on the Pi.
4. Once connected, inspect the actual configuration:

   ```sh
   hostname
   hostname -I
   nmcli device status
   nmcli connection show
   systemctl status avahi-daemon --no-pager
   systemctl status chirky.service --no-pager
   ```

   If needed, start hostname advertising with
   `sudo systemctl enable --now avahi-daemon`. `hostname -I` lists addresses
   for all connected interfaces; use `nmcli device show wlan0` to isolate Wi-Fi.
5. Correct a stale `host`, `identityFile` or `knownHostsFile` in that Pi's
   entry in `workshop/config.local.json`, then restart the workshop. A reachable Pi
   with a stopped console may still appear offline in workshop status; SSH
   and the service checks above distinguish that from a networking failure.

Keep a small inventory of hostname, location, Wi-Fi name, Ethernet/Wi-Fi MAC
addresses and SSH host-key fingerprint. Print MACs on the Pi with
`ip -brief link` and its public host-key fingerprint with
`ssh-keygen -lf /etc/ssh/ssh_host_ed25519_key.pub`. This helps distinguish
several Pis in the router list. Do not erase host-key warnings blindly after
an address is reused; verify the intended Pi or a deliberate reimage first.

## Migrate an existing static installation

Changing this repository does **not** reconfigure a running Pi. Older devices
may still be named `retroarc` and use static `192.168.137.2`. Get working SSH
access first; simply plugging an old static Pi into another LAN does not give
it DHCP. If necessary, temporarily put a computer's wired adapter on
`192.168.137.1/24` on an isolated link, then restore its automatic settings
after migration. If you have a previously known link-local IPv6 address, it
can also work on the same cable; its `%interface-index` must match the
computer's current Ethernet interface, so do not reuse an old suffix blindly.

For a full migration, run the installer against the **currently reachable**
address/name, retaining a unique intended hostname:

```powershell
.\provision\install.ps1 -HostName retroarc.local -PiName chirky-shed -IdentityFile $env:USERPROFILE\.ssh\id_ed25519 -NoReboot
```

This also rebuilds the console and applies the checked-in configuration.
It requires an internet route for packages (or `-Offline` if all dependencies
are already present). Configure/test Wi-Fi while the old wired connection
still works, connect Ethernet to the router, and reboot when ready. Reconnect
at `chirky-shed.local` or the router-assigned address.

For a network-only migration, copy `provision/configure-ethernet.sh` and
`provision/setup-wifi.sh` to the Pi through your existing connection. Run
`sudo sh configure-ethernet.sh` to save DHCP for Ethernet, then use the Wi-Fi
helper as above. These helpers do not rename the Pi or install packages.
To rename without a full install, also copy `provision/configure-hostname.py`
and run `sudo python3 configure-hostname.py chirky-shed`, then
`sudo systemctl restart avahi-daemon`. This updates the boot seed and cached
cloud-init settings as well as `/etc/hostname` and `/etc/hosts`; otherwise an
old first-boot name can return after reboot. Original files are kept beside
them with the suffix `.pre-chirky-hostname`.
Keep its current hostname until this step or a full provision, and ensure `avahi-daemon`
is installed/enabled before relying on `.local`. DHCP takes effect on the
next reboot/reconnection; do not unplug the only working link until a new
connection is verified.

## Updating and autonomous operation

After installation, systemd starts `chirky-host` at boot and restarts it after
a failure. `config/host.conf` selects `boot_game=launcher` or a game id.
The workshop's **Boot directly into** selector updates that setting.

The workshop's **Install project on Pi** copies/builds software and restarts
the console; it does not change hostname or network settings. Deployment
preserves the Pi's existing configuration. Full `provision/install.ps1`
reapplies OS settings and copies checked-in configuration; pass the correct
`-PiName` and use `-SkipNetwork` if keeping custom Ethernet settings.

### The console's own Mesa (optional)

`chirky.service` starts the host on the system's Mesa unless the checkout on
the Pi has a `mesa/` directory. That directory is the console's own build of
the Pi 3's GPU driver, Mesa 25.0.7 with one change to how many render jobs may
queue; [`tools/pi-mesa/README.md`](../tools/pi-mesa/README.md) has the reason,
the build and what was checked. Nothing above installs it and nothing needs
it.

- It is built on a development Mac and copied to one Pi with
  `bash tools/pi-mesa/install.sh retro@chirky.local --restart`.
- The service unit has `EnvironmentFile=-/home/retro/chirky/mesa/environment`.
  The file is part of the directory and sets `LD_LIBRARY_PATH` and
  `GBM_BACKENDS_PATH` to it; when the file is absent the line does nothing.
- **Install project on Pi**, `provision/install.ps1` and `make clean` leave
  the directory in place. `provision/install-chirky.sh` ends by saying which
  Mesa the host will use.
- `bash tools/pi-mesa/install.sh retro@chirky.local --check` says which driver
  the running host loaded.
- To remove it: `rm -rf /home/retro/chirky/mesa`, then
  `sudo systemctl restart chirky.service`. There is no other step.

A Pi installed before the unit had that line gets it from the next
**Install project on Pi**.

The service installer retires the old `two-forty` service. The workshop does
not adopt a `two-forty` folder: to keep such a Pi's calibration and launcher
list, copy `/home/retro/two-forty/config` to `/home/retro/chirky/config` on
it before the first install. Software-only deployment leaves the old
hostname/networking intact.

Validate an installed Pi (supply its actual unique hostname and boot target):

```sh
cd /home/retro/chirky
sudo sh provision/provision-pi.sh --check --hostname chirky-shed --boot-game launcher
systemctl status chirky.service
```

The first provisioning run preserves firmware configuration at
`/boot/firmware/config.txt.pre-chirky`. Network credentials are local settings;
keep the hostname/network inventory and SSH key available when rebuilding.

For development, run `wsl python3 tests/provision.py` and
`pwsh -File tests/provision_installer.ps1` on Windows. Tests use
temporary boot partitions and mocked network tools; they do not reconfigure a
live Pi. A fresh-card boot, real Wi-Fi authentication and reconnection after
reboot still require hardware verification.
