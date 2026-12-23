'use strict';

/**
 * Query connection state and USB descriptor strings of a connected HMI HID device.
 *
 * Usage:
 *   node examples/device-info.js
 *   HID_VID=0x264a HID_PID=0x232a node examples/device-info.js
 */

const { HidHandle, initHidHandle } = require('../main');

async function run() {
  const vid = process.env.HID_VID ? Number(process.env.HID_VID) : undefined;
  const pid = process.env.HID_PID ? Number(process.env.HID_PID) : undefined;

  const state = initHidHandle(vid, pid);
  console.log('HID init state:', state);

  const hid = await HidHandle();
  const info = hid.get_device_info();
  console.log('Device info:', info);
}

run().catch((err) => {
  console.error(err);
  process.exitCode = 1;
});
