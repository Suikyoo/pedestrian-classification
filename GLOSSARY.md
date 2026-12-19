# Glossary

**Uplink**
The connection a device uses to reach the server. Today this is Wi-Fi.
_Avoid_: "network" (ambiguous with the Setup Network), "connection".

**Network Credentials**
What an Uplink needs to connect: for Wi-Fi, an SSID and password. Also holds the broker address the device reports to.

**Provisioning Mode**
A temporary device state in which the device offers itself for configuration instead of doing its normal work. Entered when the device has no Network Credentials or when the installer asks for it. Left when valid Network Credentials are saved or when it times out.
_Avoid_: "AP mode", "config mode", "setup mode".

**Setup Network**
The private Wi-Fi network the device broadcasts only during Provisioning Mode. The installer joins it from a phone to configure the device. It is protected by a password unique to each device, printed on the device's label.

**Installer**
The person on site who joins the Setup Network and enters Network Credentials. Distinct from an operator who watches the dashboard.

**Provisioning Button**
The physical button on the device that, when held while the device is running, sends it into Provisioning Mode.
