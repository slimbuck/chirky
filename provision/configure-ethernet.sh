#!/bin/sh
# Save Ethernet settings without dropping the current SSH connection.
set -eu

address=${1:-dhcp}
if [ "$#" -gt 1 ]; then
    echo "Usage: sudo sh provision/configure-ethernet.sh [dhcp|IPv4/CIDR]" >&2
    exit 2
fi
if [ "$address" != dhcp ]; then
    python3 -c 'import ipaddress, sys; ipaddress.IPv4Interface(sys.argv[1])' "$address"
fi
if [ "$(id -u)" -ne 0 ]; then
    echo "Run this script with sudo." >&2
    exit 1
fi

# Prefer the profile actually serving eth0, not an unrelated USB adapter.
connection=$(nmcli -g GENERAL.CON-UUID device show eth0)
case "$connection" in
    ''|--)
        connection=
        for uuid in $(nmcli -g UUID connection show); do
            if [ "$(nmcli -g connection.type connection show uuid "$uuid")" = 802-3-ethernet ] &&
               [ "$(nmcli -g connection.interface-name connection show uuid "$uuid")" = eth0 ]; then
                connection=$uuid
                break
            fi
        done
        if [ -z "$connection" ]; then
            nmcli connection add type ethernet ifname eth0 con-name chirky-ethernet \
                connection.autoconnect-priority 100 >/dev/null
            connection=$(nmcli -g connection.uuid connection show id chirky-ethernet)
        fi ;;
esac

if [ "$address" = dhcp ]; then
    nmcli connection modify uuid "$connection" \
        connection.autoconnect yes \
        ipv4.method auto ipv4.addresses "" ipv4.gateway "" ipv4.dns "" ipv4.routes "" \
        ipv4.ignore-auto-dns no ipv4.ignore-auto-routes no ipv4.never-default no \
        ipv6.method auto ipv6.addresses "" ipv6.gateway "" ipv6.dns "" ipv6.routes "" \
        ipv6.ignore-auto-dns no ipv6.ignore-auto-routes no ipv6.never-default no
else
    nmcli connection modify uuid "$connection" \
        connection.autoconnect yes \
        ipv4.method manual ipv4.addresses "$address" \
        ipv4.gateway "" ipv4.dns "" ipv4.routes "" ipv6.method link-local
fi
echo "Ethernet saved: $address ($connection). Takes effect after reboot or reconnection."
