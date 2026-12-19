#!/usr/bin/env python3
"""Rename a Trixie Pi without cloud-init restoring its first-boot hostname."""
import argparse
import os
from pathlib import Path
import re
import shutil
import subprocess


def configure_files(root: Path, hostname: str) -> None:
    if not re.fullmatch(r"[A-Za-z0-9](?:[A-Za-z0-9-]{0,61}[A-Za-z0-9])?", hostname):
        raise ValueError("Hostname must be a single DNS label of at most 63 characters")
    updates = {}
    # NoCloud's boot seed and cached user config can otherwise undo hostnamectl.
    for relative in ("boot/firmware/user-data", "var/lib/cloud/instance/user-data.txt",
                     "var/lib/cloud/instance/cloud-config.txt"):
        path = root / relative
        if not path.exists():
            continue
        text = path.read_text(encoding="utf-8")
        if not text.lstrip().startswith("#cloud-config\n"):
            raise ValueError(f"Expected plain Raspberry Pi cloud-config: {path}")
        values = {"hostname": hostname, "preserve_hostname": "true", "manage_etc_hosts": "false"}
        if re.search(r"^fqdn:", text, re.MULTILINE):
            values["fqdn"] = hostname
        for key, value in values.items():
            pattern = rf"^{key}:.*$"
            line = f"{key}: {value}"
            if re.search(pattern, text, re.MULTILINE):
                text = re.sub(pattern, line, text, flags=re.MULTILINE)
            else:
                text = text.rstrip() + "\n" + line + "\n"
        updates[path] = text
    hosts = root / "etc/hosts"
    text = hosts.read_text(encoding="utf-8")
    line = f"127.0.1.1\t{hostname}"
    if re.search(r"^\s*127\.0\.1\.1\s+.*$", text, re.MULTILINE):
        text = re.sub(r"^\s*127\.0\.1\.1\s+.*$", line, text, flags=re.MULTILINE)
    else:
        text = text.rstrip() + "\n" + line + "\n"
    updates[hosts] = text
    updates[root / "etc/hostname"] = hostname + "\n"
    if (root / "etc/cloud/cloud.cfg.d").is_dir():
        updates[root / "etc/cloud/cloud.cfg.d/99-chirky-hostname.cfg"] = (
            "# Chirky owns hostname and the local hosts entry after provisioning.\n"
            "preserve_hostname: true\nmanage_etc_hosts: false\n"
        )
    # Validate every input before writing; retain original file permissions.
    for path, text in updates.items():
        if path.exists():
            backup = path.with_name(path.name + ".pre-chirky-hostname")
            if not backup.exists():
                shutil.copy2(path, backup)
        path.write_text(text, encoding="utf-8")


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("hostname")
    args = parser.parse_args()
    if os.geteuid() != 0:
        raise SystemExit("Run with sudo.")
    configure_files(Path("/"), args.hostname)
    subprocess.run(["hostnamectl", "set-hostname", args.hostname], check=True)
    print(f"Hostname saved: {args.hostname}.local (including cloud-init persistence)")


if __name__ == "__main__":
    main()
