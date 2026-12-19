#!/usr/bin/env python3
"""Provisioning regression tests: temporary cards and mocked Pi commands only."""
import contextlib
import importlib.util
import io
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location("configure_card", ROOT / "provision/configure_card.py")
card = importlib.util.module_from_spec(spec)
spec.loader.exec_module(card)
hostname_spec = importlib.util.spec_from_file_location("configure_hostname", ROOT / "provision/configure-hostname.py")
hostname_module = importlib.util.module_from_spec(hostname_spec)
hostname_spec.loader.exec_module(hostname_module)


class HostnameTests(unittest.TestCase):
    def test_rename_updates_boot_seed_cache_and_hosts_without_touching_credentials(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            (root / "etc/cloud/cloud.cfg.d").mkdir(parents=True)
            original = "#cloud-config\nhostname: retroarc\nmanage_etc_hosts: true\nusers:\n  - name: retro\n# credential fixture stays unchanged\n"
            sources = ("boot/firmware/user-data", "var/lib/cloud/instance/user-data.txt",
                       "var/lib/cloud/instance/cloud-config.txt")
            for relative in sources:
                path = root / relative
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_text(original)
                path.chmod(0o600)
            (root / "etc/hostname").write_text("retroarc\n")
            (root / "etc/hosts").write_text("127.0.0.1 localhost\n127.0.1.1 retroarc\n::1 localhost\n")
            hostname_module.configure_files(root, "chirky-shed")
            hostname_module.configure_files(root, "chirky-shed")
            for relative in sources:
                path = root / relative
                text = path.read_text()
                self.assertIn("hostname: chirky-shed\n", text)
                self.assertIn("preserve_hostname: true\n", text)
                self.assertIn("manage_etc_hosts: false\n", text)
                self.assertIn("users:\n  - name: retro\n# credential fixture stays unchanged\n", text)
                self.assertEqual(path.with_name(path.name + ".pre-chirky-hostname").read_text(), original)
                if os.name != "nt":
                    self.assertEqual(path.stat().st_mode & 0o777, 0o600)
            self.assertEqual((root / "etc/hostname").read_text(), "chirky-shed\n")
            self.assertEqual((root / "etc/hosts").read_text(), "127.0.0.1 localhost\n127.0.1.1\tchirky-shed\n::1 localhost\n")

    def test_unrecognised_userdata_fails_before_modifying_any_file(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            path = root / "boot/firmware/user-data"
            path.parent.mkdir(parents=True)
            path.write_text("Content-Type: multipart/mixed\n")
            with self.assertRaises(ValueError):
                hostname_module.configure_files(root, "chirky-shed")
            self.assertEqual(path.read_text(), "Content-Type: multipart/mixed\n")


class CardTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.boot = Path(self.temp.name)
        self.original = {
            "config.txt": "[all]\ndtparam=audio=on\n# keep me\n",
            "user-data": '#cloud-config\nhostname: imager-pi\n# country setup\n',
            "network-config": '# Imager Wi-Fi credentials and country\n',
        }
        for name, contents in self.original.items():
            (self.boot / name).write_text(contents)
        self.key = self.boot / "test.pub"
        self.key.write_text("ssh-ed25519 TEST-PUBLIC-KEY fixture\n")

    def run_card(self, *args, password="fixture-password"):
        output = io.StringIO()
        with patch.object(sys, "argv", ["configure_card", "--drive", str(self.boot),
                                        "--ssh-key", str(self.key), *args]), \
             patch.object(card.getpass, "getpass", return_value=password), \
             contextlib.redirect_stdout(output), contextlib.redirect_stderr(output):
            card.main()
        return output.getvalue()

    def test_default_dhcp_and_identity(self):
        output = self.run_card()
        network = (self.boot / "network-config").read_text()
        self.assertIn("dhcp4: true", network)
        self.assertIn("dhcp6: true", network)
        self.assertIn("optional: true", network)
        self.assertNotIn("addresses:", network)
        user = (self.boot / "user-data").read_text()
        self.assertIn("hostname: chirky\n", user)
        self.assertIn("ssh_pwauth: false", user)
        self.assertIn(self.key.read_text().strip(), user)
        self.assertIn("chirky.local", output)

    def test_static_ethernet_does_not_make_wifi_static(self):
        self.run_card("--address", "192.168.137.2/24", "--wifi-ssid", "Shed",
                      "--wifi-country", "gb", "--hostname", "chirky-shed")
        text = (self.boot / "network-config").read_text()
        ethernet, wifi = text.split("  wifis:\n")
        self.assertIn('addresses: ["192.168.137.2/24"]', ethernet)
        self.assertIn("dhcp4: false", ethernet)
        self.assertIn("dhcp4: true", wifi)
        self.assertIn('regulatory-domain: "GB"', wifi)
        self.assertIn("hostname: chirky-shed\n", (self.boot / "user-data").read_text())

    def test_wifi_quotes_and_password_not_logged(self):
        ssid = 'Shed: "oak" \\ café'
        password = 'secret: "quotes" \\ #literal'
        output = self.run_card("--wifi-ssid", ssid, "--wifi-country", "GB", password=password)
        text = (self.boot / "network-config").read_text()
        self.assertIn(f"        {json.dumps(ssid)}:\n", text)
        self.assertIn(f"          password: {json.dumps(password)}\n", text)
        self.assertNotIn(password, output)
        self.assertEqual(text.count("dhcp4: true"), 2)

    def test_preserves_imager_files_byte_for_byte_without_key(self):
        self.key.unlink()
        self.run_card("--keep-imager-config")
        for name in ("network-config", "user-data"):
            self.assertEqual((self.boot / name).read_bytes(), self.original[name].encode())
        self.assertIn("# keep me", (self.boot / "config.txt").read_text())
        self.assertIn("dtoverlay=audremap", (self.boot / "config.txt").read_text())

    def test_invalid_options_leave_card_untouched(self):
        for args in (("--wifi-ssid", "Shed"), ("--wifi-country", "GB"),
                     ("--address", "999.1.2.3/24"), ("--hostname", "bad/name"),
                     ("--keep-imager-config", "--address", "192.168.1.2/24")):
            with self.subTest(args=args), self.assertRaises(SystemExit):
                self.run_card(*args)
            for name, original in self.original.items():
                self.assertEqual((self.boot / name).read_text(), original)

    def test_invalid_password_does_not_partially_prepare_card(self):
        with self.assertRaises(SystemExit):
            self.run_card("--wifi-ssid", "Shed", "--wifi-country", "GB", password="short")
        for name, original in self.original.items():
            self.assertEqual((self.boot / name).read_text(), original)


MOCK = '''#!/usr/bin/env python3
import json, os, pathlib, sys
name = pathlib.Path(sys.argv[0]).name
a = sys.argv[1:]
with open(os.environ["NETWORK_TEST_LOG"], "a") as f:
    f.write(json.dumps([name, *a]) + "\\n")
if name == "id": print("0")
elif name == "hostname": print("chirky-shed")
elif name == "nmcli":
    if a[:3] == ["--ask", "device", "wifi"]:
        sys.exit(int(os.environ.get("WIFI_FAIL", "0")))
    if a[:2] == ["-g", "GENERAL.CON-UUID"]:
        print("wifi-uuid" if a[-1] == "wlan0" else os.environ.get("ETH_ACTIVE", "eth-uuid"))
    elif a == ["-g", "UUID", "connection", "show"]:
        print("usb-uuid\\neth-uuid" if os.environ.get("ETH_SAVED") else "usb-uuid")
    elif a[:2] == ["-g", "connection.type"]: print("802-3-ethernet")
    elif a[:2] == ["-g", "connection.interface-name"]:
        print("eth0" if a[-1] == "eth-uuid" else "usb0")
    elif a[:2] == ["-g", "connection.uuid"]: print("new-uuid")
'''


@unittest.skipIf(os.name == "nt", "Run shell tests through WSL")
class NetworkTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.directory = Path(self.temp.name)
        for name in ("nmcli", "raspi-config", "id", "hostname"):
            tool = self.directory / name
            tool.write_text(MOCK)
            tool.chmod(0o755)
        self.log = self.directory / "log"
        self.env = dict(os.environ, PATH=f"{self.directory}:{os.environ['PATH']}",
                        NETWORK_TEST_LOG=str(self.log))

    def run_script(self, name, *args, **env):
        result = subprocess.run(["sh", str(ROOT / "provision" / name), *args],
                                env=dict(self.env, **env), capture_output=True, text=True)
        calls = [json.loads(line) for line in self.log.read_text().splitlines()] if self.log.exists() else []
        return result, calls

    def test_dhcp_clears_static_settings_without_disconnecting(self):
        result, calls = self.run_script("configure-ethernet.sh")
        self.assertEqual(result.returncode, 0, result.stderr)
        modifications = [c for c in calls if c[1:3] == ["connection", "modify"]]
        self.assertEqual(len(modifications), 1)
        change = modifications[0]
        self.assertEqual(change[3:5], ["uuid", "eth-uuid"])
        for key, value in {"ipv4.method": "auto", "ipv4.addresses": "",
                           "ipv4.gateway": "", "ipv4.dns": "", "ipv4.routes": "",
                           "ipv6.method": "auto", "connection.autoconnect": "yes"}.items():
            self.assertEqual(change[change.index(key) + 1], value)
        self.assertFalse(any("up" in c or "down" in c or "reapply" in c for c in calls))
        self.assertFalse(any("wlan0" in c for c in calls))

    def test_disconnected_ethernet_reuses_correct_saved_profile(self):
        result, calls = self.run_script("configure-ethernet.sh", ETH_ACTIVE="--", ETH_SAVED="1")
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertFalse(any(c[1:3] == ["connection", "add"] for c in calls))
        change = next(c for c in calls if c[1:3] == ["connection", "modify"])
        self.assertEqual(change[3:5], ["uuid", "eth-uuid"])

    def test_new_profile_when_only_usb_ethernet_exists(self):
        result, calls = self.run_script("configure-ethernet.sh", ETH_ACTIVE="--")
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertTrue(any(c[1:3] == ["connection", "add"] and "eth0" in c for c in calls))
        change = next(c for c in calls if c[1:3] == ["connection", "modify"])
        self.assertEqual(change[3:5], ["uuid", "new-uuid"])

    def test_static_address_requires_explicit_argument(self):
        result, calls = self.run_script("configure-ethernet.sh", "192.168.137.2/24")
        self.assertEqual(result.returncode, 0, result.stderr)
        change = next(c for c in calls if c[1:3] == ["connection", "modify"])
        self.assertEqual(change[change.index("ipv4.method") + 1], "manual")
        self.assertEqual(change[change.index("ipv4.addresses") + 1], "192.168.137.2/24")

    def test_bad_static_address_never_calls_networkmanager(self):
        result, calls = self.run_script("configure-ethernet.sh", "999.2.3.4/24")
        self.assertNotEqual(result.returncode, 0)
        self.assertEqual(calls, [])

    def test_wifi_uses_prompt_and_keeps_ssid_one_argument(self):
        ssid = 'Shed "oak"; literal $text'
        result, calls = self.run_script("setup-wifi.sh", "gb", ssid)
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn(["raspi-config", "nonint", "do_wifi_country", "GB"], calls)
        self.assertIn(["nmcli", "--ask", "device", "wifi", "connect", ssid, "ifname", "wlan0"], calls)
        scan = calls.index(["nmcli", "device", "wifi", "list", "ifname", "wlan0", "--rescan", "yes"])
        connect = calls.index(["nmcli", "--ask", "device", "wifi", "connect", ssid, "ifname", "wlan0"])
        self.assertLess(scan, connect)
        self.assertFalse(any("eth0" in c for c in calls))
        change = next(c for c in calls if c[1:3] == ["connection", "modify"])
        self.assertEqual(change[3:5], ["uuid", "wifi-uuid"])
        self.assertEqual(change[change.index("ipv4.method") + 1], "auto")

    def test_failed_wifi_auth_does_not_change_profiles(self):
        result, calls = self.run_script("setup-wifi.sh", "GB", "Shed", WIFI_FAIL="10")
        self.assertEqual(result.returncode, 10)
        self.assertFalse(any(c[1:3] == ["connection", "modify"] for c in calls))

    def test_bad_country_never_changes_network(self):
        result, calls = self.run_script("setup-wifi.sh", "invalid", "Shed")
        self.assertNotEqual(result.returncode, 0)
        self.assertEqual(calls, [])


if __name__ == "__main__":
    unittest.main()
