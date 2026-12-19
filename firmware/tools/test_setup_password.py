"""Run with: python -m pytest tools/test_setup_password.py (or python tools/test_setup_password.py).

The expected values also appear in test/host/test_setup_ap.c, so the label helper and the firmware agree."""
import os
import sys

sys.path.insert(0, os.path.dirname(__file__))
from setup_password import setup_password, setup_ssid  # noqa: E402


def test_matches_firmware_vectors():
    assert setup_ssid("aa:bb:cc:dd:ee:ff") == "PedAlert-EEFF"
    assert setup_password("aa:bb:cc:dd:ee:ff") == "QAR3HRVYN3"
    assert setup_password("01-23-45-67-89-ab") == "4WD5QJH8CK"
    assert setup_password("AABBCCDDEEFF", "other") == "J2Q27DD5EW"


if __name__ == "__main__":
    test_matches_firmware_vectors()
    print("ok")
