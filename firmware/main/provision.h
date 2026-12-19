#pragma once

/* Provisioning Mode: broadcasts the Setup Network and serves the setup portal. Camera, detection and
 * MQTT are not running. Never returns: the device restarts after credentials are saved, after the
 * network is forgotten, or after 10 minutes without any request. */
void provision_run(void) __attribute__((noreturn));
