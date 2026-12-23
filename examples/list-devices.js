'use strict';

/**
 * List all connected USB HID devices with matched board profiles.
 *
 * Usage:
 *   node examples/list-devices.js
 *   node examples/list-devices.js --vid 0x0483
 *   node examples/list-devices.js --profile esp32-hid
 */

const { enumerateDevices, matchDeviceToProfile } = require('../main');

function parseFlag(flag) {
  const idx = process.argv.indexOf(flag);
  return idx !== -1 && idx + 1 < process.argv.length ? process.argv[idx + 1] : undefined;
}

const vidArg = parseFlag('--vid');
const pidArg = parseFlag('--pid');
const profileArg = parseFlag('--profile');

const filter = {};
if (vidArg) filter.vendorId = Number(vidArg);
if (pidArg) filter.productId = Number(pidArg);
if (profileArg) filter.profile = profileArg;

const devices = Object.keys(filter).length > 0 ? enumerateDevices(filter) : enumerateDevices();

console.log(`Found ${devices.length} USB HID device(s):`);
for (const dev of devices) {
  const profile = matchDeviceToProfile(dev);
  const vidHex = `0x${dev.vendorId.toString(16).padStart(4, '0')}`;
  const pidHex = `0x${dev.productId.toString(16).padStart(4, '0')}`;
  console.log(
    `- [${vidHex}:${pidHex}] ${dev.manufacturer || '(unknown)'} / ${dev.product || '(unknown)'} ` +
      `(if=${dev.interfaceNumber}, usagePage=0x${dev.usagePage.toString(16)}, profile=${profile.id})`
  );
  console.log(`  path: ${dev.path}`);
}
