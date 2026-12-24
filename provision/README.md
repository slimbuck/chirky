# Setting up and finding a Chirky Pi

Use **Raspberry Pi OS Lite (64-bit), Trixie (Debian 13)** with Raspberry Pi
Imager. This is the tested OS for the Pi 3B+ and RGBerry SCART hardware, and
setting up refuses another. A Pi is set up from **Chirky Workshop** on the
developer's computer, in three steps: the card, the Pi's system, the console.
Nothing is compiled on the Pi, and no source is copied to it.

The defaults are user `retro`, **DHCP on Ethernet and Wi-Fi**, and access by
name: a Pi called `chirky-shed` is `chirky-shed.local`. A router supplies the
IP address; Avahi advertises the name through mDNS on the local network. A
direct cable to a laptop without DHCP/internet sharing is not the normal
setup. Connect the Pi to a router or switch on the same LAN as the
development computer.

Chirky boots and plays without a network or workshop. Network access is for
setting up, updates, remote administration and optional game services.

## Before you start

- The computer needs what `sh tools/setup.sh --check` lists, Python 3,
  OpenSSH and an SSH key. Without a key, run `ssh-keygen -t ed25519` and keep
  the private half on your computer; an encrypted key needs to be loaded into
  your SSH agent.
- Give the Pi a name of its own and list it in the gitignored
  `workshop/config.local.json`, then start the workshop
  (`npm start --prefix workshop`):

  ```json
  {
    "devices": [
      { "name": "chirky-shed", "host": "chirky-shed.local", "identityFile": "/Users/YOU/.ssh/id_ed25519" }
    ]
  }
  ```

  The name is the Pi's hostname. The key written to its card is the public
  half of `identityFile` (the file beside it ending `.pub`).
- A Pi that is already a console holds things that are its own: its picture
  calibration, TV and sound choices, controller mappings and saved games.
  Before flashing its card again, keep a copy: **Set up a Pi > Keep a copy**,
  or `node tools/device.cjs backup chirky-shed`. Copies are kept in the
  ignored `build/pi-backups/<name>/`. **Put the latest back**
  (`node tools/device.cjs restore chirky-shed`) returns them once the Pi is
  set up.

Each step below is on the workshop's **Set up a Pi** page, for the Pi selected
in its **Devices** table, and is a command as well.

## 1. The card

Flash Raspberry Pi OS Lite 64-bit Trixie with Raspberry Pi Imager and put the
card back in the computer. **Before the card's first start**, on the page
choose the card, give the Wi-Fi network and its password if the Pi is to use
one, and choose **Write the card**. As commands:

```sh
node tools/device.cjs cards
CHIRKY_WIFI_PASSWORD='...' node tools/device.cjs card chirky-shed /Volumes/bootfs --wifi "Shed Wi-Fi" --country GB
```

Leave the Wi-Fi out for a cable alone. This runs
`provision/configure_card.py`, which can also be run by hand
(`python3 provision/configure_card.py --help`); it then asks for the password
privately.

Use the country where the Pi will operate. The password is written to the
card's `network-config` and nowhere else: it is not an argument, is not
logged and is not kept by the workshop. This supports a normal personal
Wi-Fi passphrase/PSK, not enterprise login or captive portals. Both
interfaces use DHCP, and unavailable interfaces are optional at boot.

The card is given the Pi's name, user `retro` with your SSH key, the hardware
groups (`gpio` among them: the console moves sound between the television and
the Pi's socket), passwordless sudo, and the RGBerry display and sound
settings in `config.txt`. It replaces what Imager's own customisation wrote.

If you set Wi-Fi, country, hostname, user and SSH public-key access in Imager
and want them kept, run the script by hand with `--keep-imager-config`: it
then changes only the display and sound configuration. Confirm that user can
run `sudo -n true`. The OS's [cloud-init networking documentation](https://www.raspberrypi.com/news/cloud-init-on-raspberry-pi-os/)
explains these first-boot files; editing them after first boot is not a
network recovery mechanism.

Eject the card, start the Pi with it and allow a few minutes for its first
start. If its `.local` name is not known on the network yet, find the Pi's
DHCP lease in the router's connected-device list: the next step can be given
that address.

## 2. The system and the console

The Pi needs internet access, for its packages. On the page, choose
**Set it up**; as a command:

```sh
node tools/device.cjs provision chirky-shed
```

The workshop then, saying each step as it ends:

1. **Reaches the Pi** over SSH and checks it is 64-bit Trixie with
   passwordless sudo.
2. **Sets up its system**: copies `provision/` beside the console and runs
   `provision/provision-pi.sh` there. That installs the packages the console
   runs on (no compiler), writes the display and sound settings, sets the
   groups, the name and Ethernet DHCP, and enables SSH and Avahi. Existing
   Wi-Fi profiles are left alone. Ethernet settings are saved without
   reconnecting the interface; they take effect at the restart.
3. **Installs the console**: an ordinary deploy of this checkout's Pi build,
   which also installs `chirky.service` on a Pi that has none.
4. **Installs the console's graphics driver** when this computer has built it
   (below). Otherwise the step is skipped and says so.
5. **Restarts the Pi**, which applies the picture and sound settings.
6. **Checks the result**: the system's settings, the build the console
   reports, that it is showing its launcher, and which driver it draws with.

It changes only what differs, so it is safe to run again on a working
console; a game in progress ends when the Pi restarts.

Options (the page has the first two):

- `--connect 192.168.0.42`: where to reach the Pi **now**, when its name is
  not known on the network yet. After its restart it is reached by its name.
- `--new-card`: the Pi's card has been flashed again since this computer last
  reached it. A new card is a new machine at an old name, which SSH refuses
  until the key the old one showed is forgotten; this forgets it
  (`ssh-keygen -R`) for this Pi's name and address. Say it only for a card
  you flashed.
- `--no-reboot`: do everything but restart; restart later to apply the
  display and saved Ethernet settings.
- `--skip-network`: leave Ethernet settings unchanged, including an existing
  static address.

Then put its settings and saves back if you kept a copy, and use
`node tools/device.cjs list` to see it beside the other consoles.

## Multiple Pis

Give each Pi a unique name before its first start: `chirky-shed`,
`chirky-lounge`. They become `chirky-shed.local` and `chirky-lounge.local`.
Do not rely on automatic name-conflict suffixes. Each Pi has its own SSH host
identity; the same development-computer public key can be authorised on each.

The workshop lists every Pi you give it and acts on the one selected in its
**Devices** table. Put each Pi and your key in the gitignored
`workshop/config.local.json`, preserving any other local options you need:

```json
{
  "devices": [
    { "name": "chirky-shed", "host": "chirky-shed.local", "identityFile": "/Users/YOU/.ssh/id_ed25519" },
    { "name": "chirky-lounge", "host": "chirky-lounge.local", "identityFile": "/Users/YOU/.ssh/id_ed25519" }
  ]
}
```

Restart the workshop after editing. The workshop does not scan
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

For a full migration, set the Pi up through whatever address or name
**currently reaches it**, under the name it is to have:

```sh
node tools/device.cjs provision chirky-shed --connect retroarc.local --no-reboot
```

It needs an internet route for packages. Configure and test Wi-Fi while the
old wired connection still works, connect Ethernet to the router, and restart
when ready. Reconnect at `chirky-shed.local` or the router-assigned address.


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

After setting up, systemd starts `chirky-host` at boot and restarts it after
a failure. `config/host.conf` selects `boot_game=launcher` or a game id.
The workshop's **Start with** selector updates that setting.

The workshop's **Install on Pi** (`node tools/device.cjs deploy <name>`)
copies the build made on the developer's computer and restarts what changed;
it does not change the Pi's name or network settings and it preserves the
Pi's own configuration. Setting a Pi up again reapplies the system's
settings; use `--skip-network` if keeping custom Ethernet settings.

### The console's own Mesa (optional)

`chirky.service` starts the host on the system's Mesa unless the console's
folder on the Pi has a `mesa/` directory. That directory is the console's own
build of the Pi 3's GPU driver, Mesa 25.0.7 with two changes;
[`tools/pi-mesa/README.md`](../tools/pi-mesa/README.md) has the reasons, the
build and what was checked. Nothing needs it, but a console without it is
slower in Buttonbrook and grows a little each time a game with large shaders
starts.

- It is built on a development Mac into `build/pi-mesa/mesa`. Setting a Pi up
  installs it from there when it has been built; a computer without the
  toolchain skips that step and says so.
- By hand: `bash tools/pi-mesa/install.sh retro@chirky.local --restart`.
- The service unit has `EnvironmentFile=-/home/retro/chirky/mesa/environment`.
  The file is part of the directory and sets `LD_LIBRARY_PATH` and
  `GBM_BACKENDS_PATH` to it; when the file is absent the line does nothing.
- A deploy and `make clean` leave the directory in place.
- `bash tools/pi-mesa/install.sh retro@chirky.local --check` says which driver
  the running host loaded.
- To remove it: `rm -rf /home/retro/chirky/mesa`, then
  `sudo systemctl restart chirky.service`. There is no other step.


The service installer retires the old `two-forty` service. The workshop does
not adopt a `two-forty` folder: to keep such a Pi's calibration and launcher
list, copy `/home/retro/two-forty/config` to `/home/retro/chirky/config` on
it before the first install. Software-only deployment leaves the old
hostname/networking intact.

Validate a Pi's system by hand (supply its actual name):

```sh
cd /home/retro/chirky
sudo sh provision/provision-pi.sh --check --hostname chirky-shed
systemctl status chirky.service
```

The first run preserves firmware configuration at
`/boot/firmware/config.txt.pre-chirky`. Network credentials are local settings;
keep the hostname/network inventory and SSH key available when rebuilding.

For development, run `python3 tests/provision.py` (through WSL on Windows)
and `node --test workshop/provision.test.js`. They use temporary boot
partitions and mocked network tools; they do not reconfigure a live Pi. A
fresh-card boot, real Wi-Fi authentication and reconnection after a restart
still require hardware verification.
