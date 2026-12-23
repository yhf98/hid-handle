'use strict';

/**
 * Open any USB HID board by path, VID/PID, or profile and exchange a HID report.
 *
 * Usage:
 *   HID_VID=0x0483 HID_PID=0x5750 node examples/generic-hid.js
 *   HID_PATH="<os-device-path>" node examples/generic-hid.js
 *   HID_PROFILE=rp2040-hid node examples/generic-hid.js
 */

const { openDevice } = require('../main');

async function run() {
  const options = {};
  if (process.env.HID_PATH) {
    options.path = process.env.HID_PATH;
  } else {
    if (process.env.HID_PROFILE) options.profile = process.env.HID_PROFILE;
    if (process.env.HID_VID) options.vendorId = Number(process.env.HID_VID);
    if (process.env.HID_PID) options.productId = Number(process.env.HID_PID);
    if (process.env.HID_SERIAL) options.serialNumber = process.env.HID_SERIAL;
  }

  if (Object.keys(options).length === 0) {
    console.error('Set HID_PATH, HID_VID+HID_PID, or HID_PROFILE to open a device.');
    console.error('Run `node examples/list-devices.js` first to discover connected boards.');
    process.exitCode = 1;
    return;
  }

  const dev = openDevice(options);
  try {
    console.log('Opened device:', dev.getInfo(), 'profile:', dev.profile.id);

    const payload = process.env.HID_PAYLOAD || 'PING';
    const written = await dev.writeReportAsync(payload);
    console.log(`Wrote ${written} bytes`);

    const reply = await dev.readAsync(dev.profile.reportSize, 1000);
    console.log(`Read ${reply.length} bytes:`, reply.toString('hex'));
  } finally {
    dev.close();
  }
}

run().catch((err) => {
  console.error(err.message || err);
  process.exitCode = 1;
});
