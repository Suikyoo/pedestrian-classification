# Device provisioning design

Status: implemented (see the manual checklist in `firmware/README.md` for what still needs a person with the hardware). Vocabulary is in `GLOSSARY.md`; the transport decision is in `docs/adr/0001-softap-portal-for-provisioning.md`.

## Problem

Wi-Fi SSID, password and MQTT URI are Kconfig values baked in at build time (`net_wifi.c`, `CONFIG_MQTT_URI`). Changing them means rebuilding and reflashing. An Installer on site needs to set them from a phone.

## Decisions

- Transport: SoftAP + captive portal (DNS catch-all). No BLE, no native app.
- Setup Network SSID `PedAlert-<last 4 of MAC>`. WPA2 password derived from the MAC with a build-time salt, printed on the device label at flash time.
- The Installer uses a phone or laptop.
- Entering Provisioning Mode:
  - No Network Credentials in NVS (first boot).
  - Provisioning Button (GPIO0/BOOT, pin set in the board header) held 5 s while the device is running.
  - Not on repeated Wi-Fi failure; existing credentials keep retrying with backoff.
- GPIO0 held at power-on or reset does not work: the ROM bootloader enters download mode. The hold must happen while the app is running. The firmware sets a start-in-Provisioning-Mode flag in NVS and reboots.
- LED feedback: fast blink while the hold counts, a distinct pattern in Provisioning Mode.
- During Provisioning Mode only the portal runs. Camera, detection and MQTT are stopped; the alert relay stays low.
- Radio runs AP+STA so the device can scan and test-connect while the Setup Network is up.
- Portal endpoints behind one static page:
  - `GET /scan`: nearby SSIDs with RSSI.
  - `POST /connect`: test the credentials; save to NVS only on success.
  - `POST /forget`: wipe saved Network Credentials.
- Fields: Wi-Fi SSID and password (scan list or typed for hidden SSIDs), MQTT URI, device id if not MAC-derived.
- Leaving: after a successful test the device saves, shows a confirmation and reboots into normal mode. With no activity for 10 minutes it reboots; with saved credentials it returns to normal mode, otherwise it re-enters Provisioning Mode.
- Saved credentials are never wiped by the button. A 5 s hold opens the portal showing the saved SSID but not the password; saving replaces everything. "Forget network" in the portal covers moving a device to a new site.
- Storage: Network Credentials in their own NVS namespace, separate from `devcfg_t` (which the server pushes remotely). Kconfig SSID/password/URI become development-only seeds, applied only when NVS is empty and the Kconfig SSID is non-empty. Production builds leave them blank.

## Out of scope

- BLE provisioning.
- Remote `reprovision` command over MQTT. Revisit after field failures.
- Cellular/SIM uplink: the Freenove board has a TF (SD) card slot, not a SIM slot.

## Testing

- Host tests (`firmware/test/host`): password derivation from the MAC, the enter-Provisioning-Mode decision, credential validation rules.
- Manual checklist added to `firmware/README.md`: first-boot portal appears, wrong password rejected and nothing saved, 5 s hold enters Provisioning Mode, 10 minute timeout, forget network, reboot into normal mode.
