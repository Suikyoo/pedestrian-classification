# Provisioning uses a SoftAP captive portal, not BLE

The device is configured by joining a Setup Network (Wi-Fi access point) the device broadcasts and filling in a web page. We considered a BLE GATT server and rejected it.

BLE would need a native app or Web Bluetooth. iOS Safari does not support Web Bluetooth, so iPhone Installers would be blocked unless we built and shipped an app. The device already has a Wi-Fi radio and an HTTP stack, a captive portal works from any phone or laptop with no install, and it can list nearby SSIDs for the Installer to pick from.

Consequences: Provisioning Mode must run the radio in AP+STA mode, so the device stops normal work while it is active. The Setup Network is protected by a per-device password so credentials are not sent over an open link.
