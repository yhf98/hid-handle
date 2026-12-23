'use strict';

/**
 * Watch for USB HID board attach / detach events in real time.
 *
 * Usage:
 *   node examples/watch-devices.js
 *   HID_VID=0x0483 node examples/watch-devices.js
 */

const { DeviceMonitor, matchDeviceToProfile } = require('../main');

const filter = process.env.HID_VID
  ? {
      vendorId: Number(process.env.HID_VID),
      ...(process.env.HID_PID ? { productId: Number(process.env.HID_PID) } : {}),
    }
  : null;

const monitor = new DeviceMonitor({
  filter,
  intervalMs: Number(process.env.HID_POLL_MS || 1000),
  unref: false,
});

monitor.on('attach', (dev) => {
  const profile = matchDeviceToProfile(dev);
  console.log(
    `[ATTACH] 0x${dev.vendorId.toString(16)}:0x${dev.productId.toString(16)} ` +
      `${dev.product || '(unknown)'} (${profile.id}) -> ${dev.path}`
  );
});

monitor.on('detach', (dev) => {
  console.log(
    `[DETACH] 0x${dev.vendorId.toString(16)}:0x${dev.productId.toString(16)} ` +
      `${dev.product || '(unknown)'} -> ${dev.path}`
  );
});

monitor.on('error', (err) => {
  console.error('[MONITOR ERROR]', err.message);
});

monitor.start();
console.log(
  `Watching USB HID devices (${monitor.getConnectedDevices().length} initially connected). Press Ctrl+C to exit.`
);

process.on('SIGINT', () => {
  monitor.stop();
  process.exit(0);
});
