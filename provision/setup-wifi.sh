#!/bin/sh
# Run interactively on the Pi, preferably through wired SSH while changing Wi-Fi.
set -eu

if [ "$#" -ne 2 ]; then
    echo 'Usage: sudo sh provision/setup-wifi.sh COUNTRY "Wi-Fi name"' >&2
    echo 'Example: sudo sh provision/setup-wifi.sh GB "Shed Wi-Fi"' >&2
    exit 2
fi
country=$(printf '%s' "$1" | tr '[:lower:]' '[:upper:]')
case "$country" in
    [A-Z][A-Z]) ;;
    *) echo "Use a two-letter country code, e.g. GB." >&2; exit 2 ;;
esac
[ -n "$2" ] || { echo "Wi-Fi name must not be empty." >&2; exit 2; }
if [ "$(id -u)" -ne 0 ]; then
    echo "Run this script with sudo." >&2
    exit 1
fi

raspi-config nonint do_wifi_country "$country"
nmcli radio wifi on
# A newly enabled radio may not have scanned yet; populate the AP list first.
nmcli device wifi list ifname wlan0 --rescan yes >/dev/null
# --ask keeps the password out of arguments and shell history; NM saves it.
nmcli --ask device wifi connect "$2" ifname wlan0
connection=$(nmcli -g GENERAL.CON-UUID device show wlan0)
case "$connection" in
    ''|--) echo "No active Wi-Fi connection was reported." >&2; exit 1 ;;
esac
nmcli connection modify uuid "$connection" connection.autoconnect yes \
    ipv4.method auto ipv4.addresses "" ipv4.gateway "" ipv4.dns "" ipv4.routes "" \
    ipv4.ignore-auto-dns no ipv4.ignore-auto-routes no ipv4.never-default no \
    ipv6.method auto ipv6.addresses "" ipv6.gateway "" ipv6.dns "" ipv6.routes "" \
    ipv6.ignore-auto-dns no ipv6.ignore-auto-routes no ipv6.never-default no
nmcli device reapply wlan0
echo "Wi-Fi saved for automatic connection. Check access before unplugging Ethernet."
nmcli -f GENERAL.DEVICE,GENERAL.STATE,IP4.ADDRESS,IP6.ADDRESS device show wlan0
printf 'Hostname: %s.local\n' "$(hostname)"
