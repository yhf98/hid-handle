'use strict';

/**
 * Push Wi-Fi credentials to a connected HMI HID device.
 *
 * Usage:
 *   HMI_WIFI_SSID="MyWiFi" HMI_WIFI_PASS="MySecret" node examples/send-wifi.js
 *   node examples/send-wifi.js "MyWiFi" "MySecret"
 */

const { HidHandle } = require('../main');

async function run() {
  const ssid = process.argv[2] || process.env.HMI_WIFI_SSID;
  const password = process.argv[3] || process.env.HMI_WIFI_PASS;

  if (!ssid || !password) {
    console.error('Usage: node examples/send-wifi.js <SSID> <PASSWORD>');
    console.error('   or: HMI_WIFI_SSID=... HMI_WIFI_PASS=... node examples/send-wifi.js');
    process.exitCode = 1;
    return;
  }

  const hid = await HidHandle();
  const res = await hid.hmi_send_wifi_info_async_handle(ssid, password);
  console.log('Wi-Fi config result:', res);
}

run().catch((err) => {
  console.error(err);
  process.exitCode = 1;
});
