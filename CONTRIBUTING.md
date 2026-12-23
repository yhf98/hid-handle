[English](CONTRIBUTING.md) | [简体中文](CONTRIBUTING.zh-CN.md)

# Contributing to hid-handle

Thank you for contributing to `hid-handle`! This guide covers local C++/JS setup across macOS, Linux, and Windows, running tests, and adding new USB HID board profiles.

---

## 1. Local Development Setup

### Prerequisites
- **Node.js `>= 18.0.0`** and **Python 3** (for `node-gyp`)
- **macOS**: Xcode Command Line Tools (`xcode-select --install`)
- **Linux (Ubuntu / Debian)**:
  ```bash
  sudo apt-get update
  sudo apt-get install -y build-essential python3 pkg-config libudev-dev libusb-1.0-0-dev
  ```
- **Windows**: Visual Studio Build Tools with **Desktop development with C++** workload.

### Clone, Build & Test

```bash
git clone https://github.com/yhf98/hid-handle.git
cd hid-handle

npm install --ignore-scripts
npm run build
npm test
```

Verify the npm package payload and live enumeration before opening a PR:

```bash
npm pack --dry-run
node examples/list-devices.js
```

---

## 2. Project Layout

- `src/generic_hid.{h,cc}` — Cross-board N-API `enumerateDevices` and `NativeHidDevice` (`Napi::ObjectWrap` + `AsyncWorker`).
- `src/export.cc`, `src/hidhandle.{h,cc}`, `src/hmi/*` — N-API module registration and legacy Sabbat HMI protocol layer (**do not break firmware wire layouts**).
- `lib/profiles.js` — Built-in `BoardProfile` registry, device matcher, and `formatReport` / `chunkPayload` helpers.
- `lib/hid-device.js` — High-level `HidDevice` wrapper and filter matching.
- `lib/device-monitor.js` — Hotplug `DeviceMonitor` (`EventEmitter`).
- `main.js` & `index.d.ts` — Public CommonJS entrypoint and TypeScript definitions.
- `test/` — Zero-hardware-required `node --test` unit test suites.
- `examples/` — Runnable CLI demos (use CLI flags or environment variables; never hardcode credentials or local paths).

---

## 3. Contributing a New `BoardProfile`

To add official support for a new USB HID board (e.g., an MCU dev kit or USB HID gadget):

1. Connect the board and inspect its descriptors:
   ```bash
   node examples/list-devices.js
   ```
   Record `vendorId`, `productId` (optional if vendor-wide), `usagePage`, `usage`, `interfaceNumber`, and the board's HID report size (`reportSize`) and report ID (`reportId`) convention.
2. Add the profile to `BUILT_IN_PROFILES` in [`lib/profiles.js`](lib/profiles.js):
   ```js
   'my-board-hid': Object.freeze({
     id: 'my-board-hid',
     name: 'My Board USB HID',
     vendorId: 0x1209,
     productId: 0x0001, // omit if matching an entire vendor family
     reportSize: 64,
     reportId: 0,
     padReports: true,
   }),
   ```
3. Add a matching test case in [`test/generic-hid.test.js`](test/generic-hid.test.js) covering `getProfile()` and `matchDeviceToProfile()`.
4. Document board-specific setup notes (firmware descriptor, `udev` rule, report size quirks) in [`docs/board-adaptation.md`](docs/board-adaptation.md) (and its Chinese counterpart [`docs/board-adaptation.zh-CN.md`](docs/board-adaptation.zh-CN.md)).

---

## 4. Pull Request Checklist

- [ ] `npm run build` compiles with **0 errors and 0 warnings**.
- [ ] `npm test` (`node --test`) passes 100% without requiring physical HID hardware.
- [ ] Any new or changed exports in `main.js` / `src/export.cc` are reflected in [`index.d.ts`](index.d.ts) and [`docs/api.md`](docs/api.md).
- [ ] Legacy HMI exports and wire byte layouts remain 100% backwards-compatible.
- [ ] `npm pack --dry-run` includes only intended package files (no firmware binaries, fonts, IDE configs, or local outputs).
- [ ] Zero hardcoded Wi-Fi credentials, tokens, or personal filesystem paths in code, tests, examples, or docs.
- [ ] Updated [`CHANGELOG.md`](CHANGELOG.md) when adding user-facing features or fixes.
