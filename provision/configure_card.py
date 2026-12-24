#!/usr/bin/env python3
"""Prepare a freshly flashed Raspberry Pi OS Trixie boot partition."""

from __future__ import annotations

import argparse
import getpass
import ipaddress
import json
import os
import re
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
RGBERRY_BLOCK = (ROOT / "provision" / "rgbberry-config.txt").read_text(encoding="utf-8")


def arguments() -> argparse.Namespace:
    parser = argparse.ArgumentParser(description="Prepare a Chirky Trixie SD card.")
    parser.add_argument("--drive", "-d", default="E:" if os.name == "nt" else "/Volumes/bootfs",
                        help="Mounted boot partition (default: E: on Windows, /Volumes/bootfs elsewhere)")
    parser.add_argument("--hostname", default="chirky")
    parser.add_argument("--user", default="retro")
    parser.add_argument("--address", help="Optional static Ethernet IPv4/CIDR (default: DHCP)")
    parser.add_argument("--wifi-ssid", help="Wi-Fi network name; its password is asked for privately, "
                        "or read from CHIRKY_WIFI_PASSWORD in the environment")
    parser.add_argument("--wifi-country", help="Two-letter Wi-Fi country code, e.g. GB")
    parser.add_argument("--keep-imager-config", action="store_true",
                        help="Preserve Imager user-data and network-config, including Wi-Fi")
    parser.add_argument("--ssh-key", default=os.path.expanduser("~/.ssh/id_ed25519.pub"))
    parser.add_argument("--no-ssh-key", action="store_true")
    args = parser.parse_args()
    if not re.fullmatch(r"[A-Za-z0-9](?:[A-Za-z0-9-]{0,61}[A-Za-z0-9])?", args.hostname):
        parser.error("--hostname must be a single DNS label of at most 63 characters")
    if not re.fullmatch(r"[a-z_][a-z0-9_-]*", args.user):
        parser.error("--user must be a Linux account name")
    if args.address:
        try:
            args.address = str(ipaddress.IPv4Interface(args.address))
        except ValueError:
            parser.error("--address must be an IPv4 address/CIDR")
    if args.keep_imager_config and (args.address or args.wifi_ssid or args.wifi_country):
        parser.error("--keep-imager-config cannot be combined with network overrides")
    if bool(args.wifi_ssid) != bool(args.wifi_country):
        parser.error("--wifi-ssid and --wifi-country must be supplied together")
    if args.wifi_country:
        args.wifi_country = args.wifi_country.upper()
        if not re.fullmatch(r"[A-Z]{2}", args.wifi_country):
            parser.error("--wifi-country must be a two-letter country code")
    return args


def configure_boot(boot: Path) -> None:
    path = boot / "config.txt"
    text = path.read_text(encoding="utf-8")
    for brand in ("CHIRKY", "TWO FORTY"):
        begin, end = f"# BEGIN {brand} RGBERRY", f"# END {brand} RGBERRY"
        if begin in text and end in text:
            before, remainder = text.split(begin, 1)
            _, after = remainder.split(end, 1)
            text = before.rstrip() + "\n" + after.lstrip("\r\n")
    owned = {
        "dtoverlay=audremap,pins_18_19",
        "dtoverlay=vc4-kms-dpi-generic,hactive=320,hfp=16",
        "dtparam=hsync=32,hbp=39",
        "dtparam=vactive=240,vfp=3,vsync=3,vbp=16",
        "dtparam=clock-frequency=6400000,rgb666-padhi",
        "dtparam=hsync-invert,vsync-invert",
    }
    owned_keys = (
        "dtparam=audio=", "camera_auto_detect=", "display_auto_detect=",
        "disable_fw_kms_setup=", "disable_overscan=",
    )
    text = "\n".join(
        line for line in text.splitlines()
        if line.strip() not in owned and not line.strip().startswith(owned_keys)
    )
    path.write_text(text.rstrip() + "\n\n[all]\n" + RGBERRY_BLOCK.rstrip() + "\n", encoding="utf-8")


def configure_network(boot: Path, address: str | None, ssid: str | None = None,
                      country: str | None = None, password: str | None = None) -> None:
    ethernet = ("      dhcp4: false\n      dhcp6: false\n"
                f"      addresses: [{json.dumps(address)}]\n" if address else
                "      dhcp4: true\n      dhcp6: true\n")
    text = (
        "network:\n"
        "  version: 2\n"
        "  renderer: NetworkManager\n"
        "  ethernets:\n"
        "    eth0:\n"
        + ethernet + "      optional: true\n"
    )
    if ssid:
        text += (
            "  wifis:\n    wlan0:\n      dhcp4: true\n      dhcp6: true\n"
            "      optional: true\n"
            f"      regulatory-domain: {json.dumps(country)}\n"
            "      access-points:\n"
            f"        {json.dumps(ssid)}:\n"
            f"          password: {json.dumps(password)}\n"
        )
    (boot / "network-config").write_text(text, encoding="utf-8")


def configure_user(boot: Path, hostname: str, user_name: str, key: str | None) -> None:
    path = boot / "user-data"
    if key:
        quoted_key = json.dumps(key)
        path.write_text(
            "#cloud-config\n"
            f"hostname: {hostname}\n"
            "manage_etc_hosts: true\n"
            "ssh_pwauth: false\n"
            "users:\n"
            f"  - name: {user_name}\n"
            "    groups: [sudo, adm, audio, video, render, input]\n"
            "    lock_passwd: true\n"
            "    shell: /bin/bash\n"
            "    sudo: ALL=(ALL) NOPASSWD:ALL\n"
            "    ssh_authorized_keys:\n"
            f"      - {quoted_key}\n"
            "runcmd:\n"
            "  - systemctl enable ssh\n"
            "  - systemctl start ssh\n",
            encoding="utf-8",
        )
    else:
        print("No SSH key supplied: preserving Raspberry Pi Imager user-data")
    (boot / "ssh").touch()


def main() -> None:
    args = arguments()
    drive = args.drive.rstrip("\\/")
    if os.name == "nt" and len(drive) == 2 and drive[1] == ":":
        drive += "\\"
    boot = Path(drive)
    for required in ("config.txt", "user-data", "network-config"):
        if not (boot / required).exists():
            raise SystemExit(f"Not a compatible mounted boot partition: missing {boot / required}")
    key = None
    if not args.no_ssh_key and not args.keep_imager_config:
        key_path = Path(args.ssh_key).expanduser()
        if not key_path.is_file():
            raise SystemExit(f"SSH public key not found: {key_path}")
        key = key_path.read_text(encoding="utf-8").strip()
    password = None
    if args.wifi_ssid:
        # Chirky Workshop gives the password this way, so it is never an argument.
        password = os.environ.get("CHIRKY_WIFI_PASSWORD") or getpass.getpass(f"Wi-Fi password for {args.wifi_ssid}: ")
        if not (8 <= len(password.encode("utf-8")) <= 63 or
                re.fullmatch(r"[0-9a-fA-F]{64}", password)):
            raise SystemExit("Use an 8–63-byte Wi-Fi passphrase or a 64-digit hexadecimal PSK.")
    configure_boot(boot)
    if args.keep_imager_config:
        print("Preserved Imager hostname, user, SSH and network settings.")
    else:
        configure_network(boot, args.address, args.wifi_ssid, args.wifi_country, password)
        configure_user(boot, args.hostname, args.user, key)
        print(f"Prepared {boot}: {args.hostname}.local, {args.user}, Ethernet {args.address or 'DHCP'}")
    print("RGBerry 320x240p60 configured. Wi-Fi credentials, if supplied, are stored on the card.")
    print("Eject the card, start the Pi with it, then set it up from Chirky Workshop.")


if __name__ == "__main__":
    main()
