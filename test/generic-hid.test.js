'use strict';

const test = require('node:test');
const assert = require('node:assert/strict');

const {
  loadBinding,
  enumerateDevices,
  findDevices,
  HidDevice,
  DeviceMonitor,
  BUILT_IN_PROFILES,
  registerProfile,
  getProfile,
  listProfiles,
  matchDeviceToProfile,
  toBuffer,
  formatReport,
  chunkPayload,
} = require('../main');

function createMockNativeHandle() {
  let open = true;
  let nonBlocking = false;
  const writes = [];
  const featureWrites = [];

  return {
    writes,
    featureWrites,
    get nonBlocking() {
      return nonBlocking;
    },
    isOpen() {
      return open;
    },
    close() {
      open = false;
    },
    write(buf) {
      if (!open) throw new Error('Device is closed');
      writes.push(Buffer.from(buf));
      return buf.length;
    },
    async writeAsync(buf) {
      if (!open) throw new Error('Device is closed');
      writes.push(Buffer.from(buf));
      return buf.length;
    },
    read(maxLength = 64, timeoutMs = 1000) {
      if (!open) throw new Error('Device is closed');
      return Buffer.from([0xaa, 0xbb, maxLength & 0xff, timeoutMs > 0 ? 1 : 0]);
    },
    async readAsync(maxLength = 64, timeoutMs = 1000) {
      if (!open) throw new Error('Device is closed');
      return Buffer.from([0xcc, 0xdd, maxLength & 0xff, timeoutMs > 0 ? 1 : 0]);
    },
    sendFeatureReport(buf) {
      if (!open) throw new Error('Device is closed');
      featureWrites.push(Buffer.from(buf));
      return buf.length;
    },
    getFeatureReport(reportId, length = 64) {
      if (!open) throw new Error('Device is closed');
      const out = Buffer.alloc(Math.min(length, 8));
      out[0] = reportId & 0xff;
      out[1] = 0x55;
      return out;
    },
    setNonBlocking(flag) {
      nonBlocking = Boolean(flag);
    },
    getDeviceInfo() {
      return { manufacturer: 'MockVendor', product: 'MockBoard', serialNumber: 'SN-001' };
    },
  };
}

test('live enumerateDevices() runs cleanly on host and returns valid descriptors', () => {
  const binding = loadBinding();
  assert.equal(typeof binding.enumerateDevices, 'function');
  assert.equal(typeof binding.NativeHidDevice, 'function');
  assert.equal(typeof binding.NativeHidDevice.open, 'function');
  assert.equal(typeof binding.NativeHidDevice.openByPath, 'function');

  const devices = enumerateDevices();
  assert.ok(Array.isArray(devices));

  for (const dev of devices) {
    assert.equal(typeof dev.path, 'string');
    assert.equal(typeof dev.vendorId, 'number');
    assert.equal(typeof dev.productId, 'number');
    assert.equal(typeof dev.serialNumber, 'string');
    assert.equal(typeof dev.releaseNumber, 'number');
    assert.equal(typeof dev.manufacturer, 'string');
    assert.equal(typeof dev.product, 'string');
    assert.equal(typeof dev.usagePage, 'number');
    assert.equal(typeof dev.usage, 'number');
    assert.equal(typeof dev.interfaceNumber, 'number');
  }

  // Non-existent VID/PID filter returns empty array cleanly
  assert.deepEqual(enumerateDevices(0xdead, 0xbeef), []);
  assert.deepEqual(findDevices({ vendorId: 0xdead, productId: 0xbeef }), []);
});

test('NativeHidDevice open/openByPath reject invalid arguments safely', () => {
  const { NativeHidDevice } = loadBinding();

  // Wildcard 0 VID/PID must be rejected so we never open a random system HID device
  assert.throws(() => NativeHidDevice.open(0, 0), Error);
  assert.throws(() => NativeHidDevice.open(0, 0x1234), Error);
  assert.throws(() => NativeHidDevice.open(0x1234, 0), Error);
  assert.throws(() => NativeHidDevice.open(0x10000, 0x1234), Error);

  // Empty or bogus OS path must throw cleanly
  assert.throws(() => NativeHidDevice.openByPath(''), Error);
  assert.throws(() => NativeHidDevice.openByPath('/dev/nonexistent-hid-device-path'), Error);
});

test('board profiles registry and device matching work across board families', () => {
  for (const id of [
    'generic',
    'sabbat-hmi',
    'stm32-hid',
    'esp32-hid',
    'rp2040-hid',
    'linux-gadget-hid',
  ]) {
    assert.ok(BUILT_IN_PROFILES[id], `missing built-in profile ${id}`);
    assert.equal(getProfile(id).id, id);
  }

  assert.equal(matchDeviceToProfile({ vendorId: 0x264a, productId: 0x232a }).id, 'sabbat-hmi');
  assert.equal(matchDeviceToProfile({ vendorId: 0x0483, productId: 0x5750 }).id, 'stm32-hid');
  assert.equal(matchDeviceToProfile({ vendorId: 0x303a, productId: 0x4001 }).id, 'esp32-hid');
  assert.equal(matchDeviceToProfile({ vendorId: 0x2e8a, productId: 0x000a }).id, 'rp2040-hid');
  assert.equal(
    matchDeviceToProfile({ vendorId: 0x1d6b, productId: 0x0104, product: 'PineaCAM USB Gadget' }).id,
    'linux-gadget-hid'
  );
  assert.equal(matchDeviceToProfile({ vendorId: 0x9999, productId: 0x8888 }).id, 'generic');

  // Register custom profile & verify priority
  const custom = registerProfile({
    id: 'custom-test-board',
    name: 'Custom Test Board',
    vendorId: 0x1209,
    productId: 0xab12,
    reportSize: 8,
    reportId: 0,
    padReports: true,
  });
  assert.equal(custom.id, 'custom-test-board');
  assert.ok(listProfiles().some((p) => p.id === 'custom-test-board'));
  assert.equal(matchDeviceToProfile({ vendorId: 0x1209, productId: 0xab12 }).id, 'custom-test-board');
});

test('toBuffer, formatReport, and chunkPayload support 6B, 8B, and 64B report sizes', () => {
  assert.deepEqual(toBuffer('AB'), Buffer.from([0x41, 0x42]));
  assert.deepEqual(toBuffer([1, 2, 3]), Buffer.from([1, 2, 3]));
  assert.deepEqual(toBuffer(new Uint8Array([4, 5])), Buffer.from([4, 5]));
  assert.throws(() => toBuffer([256]), TypeError);

  // 64B padded with reportId=0 -> 65 bytes
  const r64 = formatReport([0x01, 0x02], { reportId: 0, reportSize: 64, pad: true });
  assert.equal(r64.length, 65);
  assert.equal(r64[0], 0x00);
  assert.equal(r64[1], 0x01);
  assert.equal(r64[2], 0x02);
  assert.equal(r64[64], 0x00);

  // Unpadded without reportId
  const raw = formatReport([0x10, 0x20], { reportId: null, reportSize: 8, pad: false });
  assert.deepEqual(raw, Buffer.from([0x10, 0x20]));

  // Oversized payload throws RangeError
  assert.throws(() => formatReport(Buffer.alloc(9), { reportSize: 8 }), RangeError);

  // Chunking across 6B, 8B, 64B report sizes
  const chunks6 = chunkPayload('abcdefghijklm', { reportId: 1, reportSize: 6, pad: true });
  assert.equal(chunks6.length, 3);
  for (const c of chunks6) {
    assert.equal(c.length, 7); // 1 reportId + 6 payload
    assert.equal(c[0], 1);
  }
  assert.equal(chunks6[2].subarray(1, 2).toString('utf8'), 'm');
  assert.equal(chunks6[2][6], 0);

  const chunks8 = chunkPayload(Buffer.alloc(16, 0x7f), { reportId: null, reportSize: 8, pad: true });
  assert.equal(chunks8.length, 2);
  assert.equal(chunks8[0].length, 8);
  assert.equal(chunks8[1].length, 8);

  const chunks64 = chunkPayload(Buffer.alloc(130, 0x33), { reportId: 0, reportSize: 64, pad: true });
  assert.equal(chunks64.length, 3);
  assert.equal(chunks64[0].length, 65);
  assert.equal(chunks64[2].length, 65);
});

test('HidDevice full lifecycle, profile framing, async I/O, and open strategies with mock binding', async () => {
  const mockHandle = createMockNativeHandle();
  const openedByPath = [];
  const openedByVidPid = [];

  const mockBinding = {
    enumerateDevices(vid, pid) {
      const list = [
        {
          path: '/mock/stm32/if0',
          vendorId: 0x0483,
          productId: 0x5750,
          serialNumber: 'STM32-01',
          releaseNumber: 0x0100,
          manufacturer: 'STMicroelectronics',
          product: 'STM32 Custom HID',
          usagePage: 0xff00,
          usage: 0x0001,
          interfaceNumber: 0,
        },
      ];
      return list.filter((d) => (!vid || d.vendorId === vid) && (!pid || d.productId === pid));
    },
    NativeHidDevice: {
      openByPath(p) {
        openedByPath.push(p);
        return mockHandle;
      },
      open(vid, pid, serial) {
        openedByVidPid.push([vid, pid, serial]);
        return mockHandle;
      },
    },
  };

  // Open via profile + usagePage discovery -> resolves path and calls openByPath
  const dev = HidDevice.open({ profile: 'stm32-hid', usagePage: 0xff00 }, { binding: mockBinding });
  assert.equal(dev.isOpen(), true);
  assert.equal(dev.profile.id, 'stm32-hid');
  assert.deepEqual(openedByPath, ['/mock/stm32/if0']);

  // Device info & non-blocking
  assert.equal(dev.getInfo().product, 'MockBoard');
  dev.setNonBlocking(true);
  assert.equal(mockHandle.nonBlocking, true);

  // Raw write + writeAsync
  assert.equal(dev.write([0x00, 0x01, 0x02]), 3);
  assert.equal(await dev.writeAsync('hi'), 2);

  // Profile-framed writeReport + writeReportAsync (stm32-hid -> reportId=0, reportSize=64, pad=true -> 65B)
  assert.equal(dev.writeReport([0xde, 0xad]), 65);
  assert.equal(mockHandle.writes[mockHandle.writes.length - 1][0], 0x00);
  assert.equal(mockHandle.writes[mockHandle.writes.length - 1][1], 0xde);
  assert.equal(await dev.writeReportAsync([0xbe, 0xef], { reportId: 2, reportSize: 8 }), 9);
  assert.equal(mockHandle.writes[mockHandle.writes.length - 1][0], 0x02);

  // Read + readAsync + feature reports
  const rSync = dev.read(32, 500);
  assert.equal(rSync[0], 0xaa);
  const rAsync = await dev.readAsync(32, 500);
  assert.equal(rAsync[0], 0xcc);
  assert.equal(dev.sendFeatureReport([0x01, 0x02, 0x03]), 3);
  assert.equal(dev.getFeatureReport(0x03, 8)[0], 0x03);

  // Dispose / close
  if (typeof Symbol.dispose === 'symbol') {
    dev[Symbol.dispose]();
  } else {
    dev.close();
  }
  assert.equal(dev.isOpen(), false);

  // Fallback to NativeHidDevice.open(vid, pid, serial) when enumeration has no match
  const mockHandle2 = createMockNativeHandle();
  mockBinding.NativeHidDevice.open = (vid, pid, serial) => {
    openedByVidPid.push([vid, pid, serial]);
    return mockHandle2;
  };
  const dev2 = HidDevice.open(
    { vendorId: 0x303a, productId: 0x4001, serialNumber: 'ESP-99' },
    { binding: mockBinding }
  );
  assert.equal(dev2.profile.id, 'esp32-hid');
  assert.deepEqual(openedByVidPid, [[0x303a, 0x4001, 'ESP-99']]);
  dev2.close();
});

test('DeviceMonitor emits attach and detach events on device list diffs', () => {
  const devA = { path: '/dev/hid-a', vendorId: 0x0483, productId: 0x5750, product: 'STM32' };
  const devB = { path: '/dev/hid-b', vendorId: 0x303a, productId: 0x4001, product: 'ESP32' };
  let current = [devA];

  const attached = [];
  const detached = [];

  const monitor = new DeviceMonitor({
    intervalMs: 100,
    enumerateFn: () => current,
    unref: true,
  });

  monitor.on('attach', (d) => attached.push(d.path));
  monitor.on('detach', (d) => detached.push(d.path));

  monitor.start();
  assert.equal(monitor.isRunning(), true);
  assert.equal(monitor.getConnectedDevices().length, 1);
  assert.deepEqual(attached, []); // initial snapshot doesn't spam attach by default

  // Plug in devB
  current = [devA, devB];
  monitor.pollNow(true);
  assert.deepEqual(attached, ['/dev/hid-b']);
  assert.equal(monitor.getConnectedDevices().length, 2);

  // Unplug devA
  current = [devB];
  monitor.pollNow(true);
  assert.deepEqual(detached, ['/dev/hid-a']);
  assert.deepEqual(monitor.getConnectedDevices().map((d) => d.path), ['/dev/hid-b']);

  monitor.stop();
  assert.equal(monitor.isRunning(), false);
});
