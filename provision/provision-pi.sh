#!/bin/sh
# The Pi's system, as a Chirky console needs it: the packages the console
# runs on, the CRT's picture and sound in the firmware's configuration, the
# user's groups, the Pi's name and its network. Chirky Workshop copies this
# folder to a Pi and runs this script (provision/README.md); it can be run
# again at any time and changes only what differs. Nothing is compiled here
# and the console itself is not installed here: that is a workshop deploy.
set -eu

chirky_user=retro
chirky_hostname=chirky
chirky_address=dhcp
chirky_boot_game=
chirky_check_only=0
chirky_skip_network=0
chirky_offline=0

usage() {
    cat <<'EOF'
Usage: sudo sh provision/provision-pi.sh [options]

  --user NAME          Runtime/login user (default: retro)
  --hostname NAME      Pi hostname (default: chirky)
  --address dhcp|CIDR  Ethernet addressing (default: dhcp; static is opt-in)
  --boot-game ID       Game loaded after boot (default: leave the console's setting)
  --skip-network       Do not alter NetworkManager settings
  --offline            Install no packages: they must already be there
  --check              Validate the current machine without changing it
EOF
}

while [ "$#" -gt 0 ]; do
    case "$1" in
        --user) chirky_user=$2; shift 2 ;;
        --hostname) chirky_hostname=$2; shift 2 ;;
        --address) chirky_address=$2; shift 2 ;;
        --boot-game) chirky_boot_game=$2; shift 2 ;;
        --skip-network) chirky_skip_network=1; shift ;;
        --offline) chirky_offline=1; shift ;;
        --check) chirky_check_only=1; shift ;;
        -h|--help) usage; exit 0 ;;
        *) echo "Unknown option: $1" >&2; usage >&2; exit 2 ;;
    esac
done

if [ "$(id -u)" -ne 0 ]; then
    echo "Run this script with sudo." >&2
    exit 1
fi
case "$chirky_hostname" in
    ''|*[!A-Za-z0-9-]*|-*|*-)
        echo "Invalid hostname: $chirky_hostname" >&2
        exit 2 ;;
esac

project_root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
boot_config=/boot/firmware/config.txt
rgb_config="$project_root/provision/rgbberry-config.txt"

validate() {
    failures=0
    check_line() {
        if ! grep -Fqx "$1" "$boot_config"; then
            echo "MISSING: $1" >&2
            failures=$((failures + 1))
        fi
    }
    check_line "dtoverlay=audremap,pins_18_19"
    check_line "dtoverlay=vc4-kms-dpi-generic,hactive=320,hfp=16"
    check_line "dtparam=hsync=32,hbp=39"
    check_line "dtparam=vactive=240,vfp=3,vsync=3,vbp=16"
    check_line "dtparam=clock-frequency=6400000,rgb666-padhi"
    check_line "dtparam=hsync-invert,vsync-invert"
    if ! id "$chirky_user" >/dev/null 2>&1; then
        echo "MISSING: user $chirky_user" >&2
        failures=$((failures + 1))
    else
        for group in audio video render input gpio; do
            if ! id -nG "$chirky_user" | tr ' ' '\n' | grep -qx "$group"; then
                echo "MISSING: $chirky_user membership in $group" >&2
                failures=$((failures + 1))
            fi
        done
    fi
    if ! systemctl is-enabled ssh >/dev/null 2>&1; then
        echo "MISSING: enabled SSH service" >&2
        failures=$((failures + 1))
    fi
    if [ "$chirky_check_only" -eq 1 ] && ! systemctl is-active avahi-daemon >/dev/null 2>&1; then
        echo "MISSING: active avahi-daemon for $chirky_hostname.local" >&2
        failures=$((failures + 1))
    fi
    if [ "$(hostname)" != "$chirky_hostname" ]; then
        echo "MISSING: hostname $chirky_hostname" >&2
        failures=$((failures + 1))
    fi
    if ! grep -Eq "^[[:space:]]*127\\.0\\.1\\.1[[:space:]]+$chirky_hostname([[:space:]]|$)" /etc/hosts; then
        echo "MISSING: /etc/hosts entry for $chirky_hostname" >&2
        failures=$((failures + 1))
    fi
    if [ -n "$chirky_boot_game" ] && [ -f "$project_root/config/host.conf" ]; then
        if ! grep -Fqx "boot_game=$chirky_boot_game" "$project_root/config/host.conf"; then
            echo "MISSING: boot_game=$chirky_boot_game" >&2
            failures=$((failures + 1))
        fi
    fi
    if [ "$failures" -ne 0 ]; then
        echo "Chirky provisioning check failed ($failures issue(s))." >&2
        return 1
    fi
    echo "Chirky OS configuration is valid."
}

if [ "$chirky_check_only" -eq 1 ]; then
    validate
    exit $?
fi

if [ ! -f "$boot_config" ] || [ ! -f "$rgb_config" ]; then
    echo "Expected Raspberry Pi boot config or RGBerry configuration is missing." >&2
    exit 1
fi
if [ ! -r /etc/os-release ] || ! grep -Eq '^VERSION_CODENAME=trixie$' /etc/os-release; then
    echo "This provisioner targets Raspberry Pi OS/Debian Trixie." >&2
    exit 1
fi
if ! id "$chirky_user" >/dev/null 2>&1; then
    echo "User does not exist: $chirky_user" >&2
    exit 1
fi

# What the console runs on. No compiler: the console and its games are built
# on the developer's machine. libgles-dev is the one set of headers, and it
# is for that machine: its first setup copies the GL declarations a Pi build
# includes from a Pi (tools/setup.sh).
packages="libdrm2 libgbm1 libegl1 libgles2 libgles-dev alsa-utils network-manager openssh-server avahi-daemon libnss-mdns raspi-config python3"
if [ "$chirky_offline" -eq 0 ]; then
    apt-get update
    DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends $packages
else
    for command_name in aplay nmcli avahi-daemon raspi-config python3; do
        command -v "$command_name" >/dev/null 2>&1 || {
            echo "Offline setup is missing a required command: $command_name" >&2
            exit 1
        }
    done
fi
# Advertise the Pi's name on the local network, whatever address it is given.
systemctl enable --now avahi-daemon
systemctl is-active --quiet avahi-daemon

if [ ! -f "$boot_config.pre-chirky" ]; then
    cp -p "$boot_config" "$boot_config.pre-chirky"
    echo "Saved $boot_config.pre-chirky"
fi

temporary=$(mktemp)
awk '
    /^# BEGIN (CHIRKY|TWO FORTY) RGBERRY$/ { skip=1; next }
    /^# END (CHIRKY|TWO FORTY) RGBERRY$/ { skip=0; next }
    !skip { print }
' "$boot_config" > "$temporary"
sed -i \
    -e '/^dtparam=audio=/d' \
    -e '/^camera_auto_detect=/d' \
    -e '/^display_auto_detect=/d' \
    -e '/^disable_fw_kms_setup=/d' \
    -e '/^disable_overscan=/d' \
    -e '/^dtoverlay=audremap,pins_18_19$/d' \
    -e '/^dtoverlay=vc4-kms-dpi-generic,hactive=320,hfp=16$/d' \
    -e '/^dtparam=hsync=32,hbp=39$/d' \
    -e '/^dtparam=vactive=240,vfp=3,vsync=3,vbp=16$/d' \
    -e '/^dtparam=clock-frequency=6400000,rgb666-padhi$/d' \
    -e '/^dtparam=hsync-invert,vsync-invert$/d' \
    "$temporary"
{
    cat "$temporary"
    printf '\n[all]\n'
    cat "$rgb_config"
} > "$boot_config"
rm -f "$temporary"

python3 "$project_root/provision/configure-hostname.py" "$chirky_hostname"
for group in audio video render input gpio; do
    getent group "$group" >/dev/null 2>&1 && usermod -aG "$group" "$chirky_user"
done
systemctl enable ssh >/dev/null
systemctl set-default multi-user.target >/dev/null

# The console's folder is its user's, whoever ran this.
if [ -n "$chirky_boot_game" ]; then
    mkdir -p "$project_root/config"
    if [ -f "$project_root/config/host.conf" ]; then
        sed -i "s/^boot_game=.*/boot_game=$chirky_boot_game/" "$project_root/config/host.conf"
    else
        printf '# Loaded automatically when the Pi boots.\nboot_game=%s\n' "$chirky_boot_game" > "$project_root/config/host.conf"
    fi
fi
chown -R "$chirky_user:$chirky_user" "$project_root"

if [ "$chirky_skip_network" -eq 0 ]; then
    sh "$project_root/provision/configure-ethernet.sh" "$chirky_address"
fi

validate
echo "The system is set up. The picture and sound settings take effect when the Pi next starts."
