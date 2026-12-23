[English](README.md) | [简体中文](README.zh-CN.md)

# hid-handle

[![CI](https://github.com/yhf98/hid-handle/actions/workflows/ci.yml/badge.svg)](https://github.com/yhf98/hid-handle/actions/workflows/ci.yml)
[![Node.js](https://img.shields.io/badge/Node.js-%3E%3D18.0.0-brightgreen.svg)](https://nodejs.org/)
[![Platform](https://img.shields.io/badge/Platform-macOS%20%7C%20Windows%20%7C%20Linux-blue.svg)](#installation--build-prerequisites)
[![TypeScript](https://img.shields.io/badge/TypeScript-Included-3178c6.svg)](index.d.ts)
[![License: MIT](https://img.shields.io/badge/License-MIT-blue.svg)](LICENSE)

**Universal Cross-Platform Multi-Board USB HID Native Addon for Node.js** (`node-addon-api` v8 + `hidapi`).

Enumerate, open, and exchange HID reports with **any USB HID microcontroller or embedded Linux gadget** on macOS, Windows, and Linux without touching C++ — including **STM32**, **ESP32-S2/S3**, **RP2040 / Raspberry Pi Pico**, **Linux ConfigFS USB HID Gadgets (MaixCAM2 / PineaCAM / Raspberry Pi)**, custom vendor HID boards, and **100% backwards compatibility** with legacy **Sabbat HMI** companion displays (`0x264a:0x232a`).

---

## Highlights

- **Zero-Compile Prebuilds (`node-gyp-build` + `prebuildify`)**: Ships N-API prebuilt binaries for macOS (arm64/x64), Windows (x64), and Linux (x64/arm64), with automatic fallback to `node-gyp rebuild`.
- **Multi-Device & Flexible Discovery**: Open multiple independent HID handles concurrently by OS `path`, `vendorId + productId (+ serialNumber)`, `usagePage / usage / interfaceNumber`, or a named `BoardProfile` (ideal for composite USB devices).
- **Event Streams, `for await` & Serialized `request()`**: `HidDevice` extends `EventEmitter` (`'data'`, `'error'`, `'close'`), supports `for await (const report of dev)`, and serializes concurrent `dev.request(payload, { match, timeoutMs })` round-trips without interleaving.
- **Upgraded `hidapi` & Raw Report Descriptors**: Linux defaults to `hidraw` (no kernel driver detach conflicts), and `dev.getReportDescriptor()` returns the device's raw HID report descriptor `Buffer`.
- **Zero-Code CLI (`npx hid-handle`)**: Inspect connected boards (`list`), profiles (`profiles`), hotplug events (`watch`), and descriptors/I/O (`probe`) directly from the terminal with `--json` output.
- **Built-In Board Profiles & Report Framing**: Ships with `generic`, `stm32-hid`, `esp32-hid`, `rp2040-hid`, `linux-gadget-hid`, and `sabbat-hmi` profiles, plus `formatReport()` / `chunkPayload()` (6B/8B/64B/512B) and runtime `registerProfile()`.
- **First-Class TypeScript & 100% Legacy Compatible**: Strict `tsc --noEmit`-verified [`index.d.ts`](index.d.ts) and full backwards compatibility with `HidHandle()`, `initHidHandle()`, and all 21 Sabbat HMI native exports.

---

## Architecture

```mermaid
flowchart TB
    App["JS / TS Application"]
    High["Universal JS Layer<br/>HidDevice · BoardProfile · DeviceMonitor · formatReport / chunkPayload"]
    Native["Node.js N-API Addon (node-addon-api v8)<br/>NativeHidDevice · enumerateDevices · 21 Legacy HMI Exports"]
    HidApi["hidapi Cross-Platform Layer"]
    OS["macOS (IOKit) · Windows (HID API) · Linux (hidraw / libusb)"]

    App --> High --> Native --> HidApi --> OS
```

---

## Installation & Build Prerequisites

- **Node.js**: `>= 18.0.0` (verified on Node 18 / 20 / 22)
- **macOS (Apple Silicon & Intel)**: Xcode Command Line Tools:
  ```bash
  xcode-select --install
  ```
- **Ubuntu / Debian Linux**: C++ toolchain and HID development headers:
  ```bash
  sudo apt-get update
  sudo apt-get install -y build-essential python3 pkg-config libudev-dev libusb-1.0-0-dev
  ```
- **Windows**: Visual Studio Build Tools (**Desktop development with C++**) + Python 3.

### Install from npm

Prebuilt N-API binaries install automatically via `node-gyp-build` when available (no compiler needed); if your platform has no prebuild, npm falls back to compiling from source:

```bash
npm install hid-handle
```

### Zero-Code CLI (`npx hid-handle`)

```bash
npx hid-handle list                         # List all connected USB HID boards
npx hid-handle profiles                     # Show built-in board profiles
npx hid-handle watch --vid 0x0483           # Stream live attach/detach events
npx hid-handle probe --vid 0x0483 --pid 0x5750 --descriptor --send "01 02" --read
```

### Build & Test from Source

```bash
npm install --ignore-scripts
npm run build
npm run typecheck
npm test
```

---

## Quickstart

### 1. Enumerate Connected USB HID Boards

```js
const { enumerateDevices, matchDeviceToProfile } = require('hid-handle');

for (const dev of enumerateDevices()) {
  const profile = matchDeviceToProfile(dev);
  console.log(
    `[0x${dev.vendorId.toString(16).padStart(4, '0')}:0x${dev.productId.toString(16).padStart(4, '0')}]`,
    dev.product || '(unknown)',
    `if=${dev.interfaceNumber}`,
    `usagePage=0x${dev.usagePage.toString(16)}`,
    `profile=${profile.id}`,
    `path=${dev.path}`
  );
}

// Filter by board profile or HID interface descriptor
const stm32Boards = enumerateDevices({ profile: 'stm32-hid', usagePage: 0xff00 });
```

### 2. Open Any Board & Exchange HID Reports

```js
const { openDevice, chunkPayload } = require('hid-handle');

// Open by OS path, VID/PID(+serialNumber), profile, or filter object
const dev = openDevice({ vendorId: 0x0483, productId: 0x5750 });

async function main() {
  try {
    console.log('Connected:', dev.getInfo(), 'profile:', dev.profile.id);

    // Profile-aware report framing (prepends reportId & pads to reportSize)
    const written = await dev.writeReportAsync(Buffer.from([0x01, 0x02, 0x03]));
    console.log('Written bytes:', written);

    // Split arbitrary payloads across fixed-size reports (e.g., 6B, 8B, 64B)
    for (const frame of chunkPayload('PING-MCU', { reportId: 0, reportSize: 8, pad: true })) {
      await dev.writeAsync(frame);
    }

    // Worker-thread read with timeout (returns empty Buffer on timeout)
    const reply = await dev.readAsync(dev.profile.reportSize, 1000);
    console.log('Reply:', reply.toString('hex'));

    // Serialized request-response with predicate matching & raw report descriptor
    const ack = await dev.request([0x01, 0x02], {
      timeoutMs: 1000,
      match: (buf) => buf[0] === 0xaa,
    });
    console.log('ACK:', ack.toString('hex'), 'Descriptor bytes:', dev.getReportDescriptor().length);

    // Or stream incoming reports with `for await` or `dev.on('data', ...)`
    for await (const report of dev) {
      console.log('Stream packet:', report.toString('hex'));
      break;
    }
  } finally {
    dev.close();
  }
}

main();
```

### 3. Register a Custom Board Profile

```js
const { registerProfile, openDevice } = require('hid-handle');

registerProfile({
  id: 'my-custom-mcu',
  name: 'My Custom MCU HID',
  vendorId: 0x1209,
  productId: 0xab12,
  reportSize: 8,
  reportId: 0,
  padReports: true,
});

const dev = openDevice({ profile: 'my-custom-mcu' });
dev.writeReport([0xaa, 0x55]);
dev.close();
```

### 4. Hotplug Monitoring (`DeviceMonitor`)

```js
const { DeviceMonitor, matchDeviceToProfile } = require('hid-handle');

const monitor = new DeviceMonitor({
  filter: { vendorId: 0x0483 },
  intervalMs: 500,
  unref: false,
});

monitor.on('attach', (dev) => {
  console.log('[ATTACH]', dev.product, matchDeviceToProfile(dev).id, dev.path);
});

monitor.on('detach', (dev) => {
  console.log('[DETACH]', dev.product, dev.path);
});

monitor.start();
```

### 5. TypeScript Usage

```ts
import {
  enumerateDevices,
  openDevice,
  type EnumeratedHidDevice,
  type NativeDeviceStrings,
} from 'hid-handle';

const list: EnumeratedHidDevice[] = enumerateDevices({ profile: 'esp32-hid' });
if (list.length > 0) {
  const dev = openDevice({ path: list[0].path });
  try {
    const info: NativeDeviceStrings = dev.getInfo();
    console.log(info.manufacturer, info.product, info.serialNumber);
  } finally {
    dev.close();
  }
}
```

### 6. Legacy Sabbat HMI Companion Display Compatibility

```js
const { HidHandle, initHidHandle } = require('hid-handle');

async function runLegacyHmi() {
  const state = initHidHandle(); // default 0x264a:0x232a, or pass custom (vid, pid)
  console.log('HID state:', state);

  const hid = await HidHandle();
  console.log('Device info:', hid.get_device_info());
  await hid.hmi_send_wifi_info_async_handle('MySSID', 'MyPassword');
}

runLegacyHmi();
```

---

## Documentation & Examples

| Resource | Description |
| --- | --- |
| [`docs/api.md`](docs/api.md) | Complete API reference (universal multi-board API, profiles, framing, monitor, native & legacy HMI exports) |
| [`docs/board-adaptation.md`](docs/board-adaptation.md) | Multi-board onboarding & OS troubleshooting (STM32, ESP32, RP2040, Linux USB Gadget, udev, macOS, Windows) |
| [`docs/migration.md`](docs/migration.md) | Upgrade & migration guide from `v1.25.x` to `v1.27.0` |
| [`examples/`](examples/) | Runnable CLI demos ([`list-devices.js`](examples/list-devices.js), [`generic-hid.js`](examples/generic-hid.js), [`watch-devices.js`](examples/watch-devices.js), [`device-info.js`](examples/device-info.js), [`send-wifi.js`](examples/send-wifi.js), [`update-screen.js`](examples/update-screen.js), [`generate-ui.js`](examples/generate-ui.js)) |
| [`CHANGELOG.md`](CHANGELOG.md) | Release history |
| [`CONTRIBUTING.md`](CONTRIBUTING.md) | Local dev setup, testing, and how to contribute a new `BoardProfile` |
| [`LICENSE`](LICENSE) | MIT License |

---

## License

[MIT](LICENSE) © 2023–2026 Yao hengfeng
