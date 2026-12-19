#!/usr/bin/env python3
"""Print the Setup Network name and password for a device, to put on its label.

The derivation matches components/core/setup_ap.c: SHA-256(salt ":" 12 lowercase hex MAC digits),
each of the first 10 bytes mapped to an alphabet by its low 5 bits.

    python tools/setup_password.py aa:bb:cc:dd:ee:ff --salt "my production salt"

The salt must equal CONFIG_SETUP_AP_SALT of the build flashed to the device.
"""
import argparse
import hashlib
import re
import sys

ALPHABET = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789"
DEFAULT_SALT = "pedalert-dev-salt"


def normalize_mac(mac: str) -> str:
    digits = re.sub(r"[^0-9a-fA-F]", "", mac).lower()
    if len(digits) != 12:
        raise ValueError("a MAC address has 12 hex digits")
    return digits


def setup_ssid(mac: str) -> str:
    return "PedAlert-" + normalize_mac(mac)[-4:].upper()


def setup_password(mac: str, salt: str = DEFAULT_SALT) -> str:
    if len(salt) > 64:  # the firmware hashes an over-long salt first
        salt = hashlib.sha256(salt.encode()).hexdigest()
    digest = hashlib.sha256(f"{salt}:{normalize_mac(mac)}".encode()).digest()
    return "".join(ALPHABET[digest[i] & 31] for i in range(10))


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("mac", help="the device MAC, with or without separators (printed in the boot log)")
    ap.add_argument("--salt", default=DEFAULT_SALT, help=f"default: {DEFAULT_SALT!r}")
    args = ap.parse_args()
    try:
        print(f"Network:  {setup_ssid(args.mac)}")
        print(f"Password: {setup_password(args.mac, args.salt)}")
    except ValueError as e:
        print(f"error: {e}", file=sys.stderr)
        return 2
    return 0


if __name__ == "__main__":
    sys.exit(main())
