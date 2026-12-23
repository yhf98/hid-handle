# API Reference

**English** | [简体中文](api.zh-CN.md)

> Applies to `hid-handle v1.27.0` (Node.js `>= 18.0.0`, N-API v8; full TypeScript declarations in [`index.d.ts`](../index.d.ts)).
>
> Related docs: [README](../README.md) | [Board Adaptation Guide](./board-adaptation.md) | [Migration Guide](./migration.md)

---

## Table of Contents

1. [Device Discovery & Opening](#1-device-discovery--opening)
2. [`HidDevice` Class](#2-hiddevice-class)
3. [Board Profiles & Report Framing](#3-board-profiles--report-framing)
4. [`DeviceMonitor` Hotplug Watcher](#4-devicemonitor-hotplug-watcher)
5. [Low-Level Native Binding (`NativeHidDevice` / `loadBinding`)](#5-low-level-native-binding-nativehiddevice--loadbinding)
6. [Legacy Sabbat HMI Compatibility API](#6-legacy-sabbat-hmi-compatibility-api)
7. [Core TypeScript Interfaces](#7-core-typescript-interfaces)

---

## 1. Device Discovery & Opening

### `enumerateDevices(filterOrVid?, pid?)`

Enumerates connected USB HID devices across macOS (IOKit), Windows (HID), and Linux (libusb / hidraw).

```ts
function enumerateDevices(): EnumeratedHidDevice[];
function enumerateDevices(vendorId: number, productId?: number): EnumeratedHidDevice[];
function enumerateDevices(filter: DeviceFilter): EnumeratedHidDevice[];
```

- **No arguments** (or `null` / `undefined`): returns all connected HID devices (`hid_enumerate(0, 0)`).
- **Numeric `(vendorId, productId?)`**: filters by VID and optional PID (`0` = wildcard for that field).
- **Filter object (`DeviceFilter`)**: matches by any combination of `path`, `vendorId`, `productId`, `serialNumber`, `usagePage`, `usage`, `interfaceNumber`, `manufacturer` (case-insensitive substring or `RegExp`), `product` (substring or `RegExp`), and `profile` (profile ID string or `BoardProfile` object).
- **Errors**: throws `TypeError` for invalid argument types; throws `RangeError` if numeric VID/PID is outside `0x0000..0xFFFF`.

```js
const { enumerateDevices } = require('hid-handle');

const all = enumerateDevices();
const stm32 = enumerateDevices({ profile: 'stm32-hid' });
const vendorIf = enumerateDevices({ vendorId: 0x0483, usagePage: 0xff00 });
```

### `findDevices(filter?)`

Semantic alias for `enumerateDevices(filter || undefined)`.

```ts
function findDevices(filter?: DeviceFilter): EnumeratedHidDevice[];
```

### `openDevice(options)`

Convenience entrypoint calling `HidDevice.open(options, { binding: loadBinding() })`.

```ts
function openDevice(options: string | OpenDeviceOptions): HidDevice;
```

```js
const { openDevice } = require('hid-handle');

const dev1 = openDevice({ vendorId: 0x0483, productId: 0x5750 });
const dev2 = openDevice({ profile: 'esp32-hid', interfaceNumber: 1 });
const dev3 = openDevice('/dev/hidraw0'); // open directly by OS path
```

---

## 2. `HidDevice` Class

High-level multi-device USB HID wrapper (`extends EventEmitter`) with profile-aware report framing, event-driven continuous reading, `for await` async iteration, serialized request/response, and raw report descriptor inspection. Each instance owns an independent native handle, allowing multiple boards to be opened and operated concurrently.

### Constructor

```ts
new HidDevice(
  nativeHandle: NativeHidDevice,
  meta?: Partial<EnumeratedHidDevice>,
  profile?: BoardProfile | null
)
```

- `nativeHandle`: underlying `NativeHidDevice` (or a mock handle in unit tests).
- `meta`: enumerated descriptor metadata (`path`, `vendorId`, `productId`, `interfaceNumber`, etc.), stored on `device.meta`.
- `profile`: explicit board profile; when omitted or `null`, resolved automatically via `matchDeviceToProfile(meta)` and stored on `device.profile`.

### Static Method `HidDevice.open(options, context?)`

```ts
static open(
  options: string | OpenDeviceOptions,
  context?: { binding?: HidHandleBinding }
): HidDevice
```

**Resolution order**:
1. **String path or non-empty `options.path`**: calls `NativeHidDevice.openByPath(path)` directly.
2. **Interface / usage / string / partial filter** (`usagePage`, `usage`, `interfaceNumber`, `manufacturer`, `product`, VID-only, or profile without full VID+PID): enumerates and filters matching devices, then opens the first match by `target.path`. Throws `Error` if no device matches.
3. **Explicit `vendorId` + `productId` (+ optional `serialNumber`)**: attempts enumeration first to resolve exact `path` and full metadata; falls back to `NativeHidDevice.open(vendorId, productId, serialNumber?)`.
4. Throws `TypeError` if no valid selector is supplied; throws `Error` if opening fails (not found, permission denied, or OS exclusive lock).

### Instance Properties & Methods

| Member | Signature | Defaults & Behavior |
| --- | --- | --- |
| `meta` | `Partial<EnumeratedHidDevice>` | Copy of device descriptor metadata (`path`, `vendorId`, `productId`, etc.) |
| `profile` | `BoardProfile` | Active board profile supplying defaults for `writeReport` / `writeReportAsync` |
| `isOpen()` | `() => boolean` | Returns whether the underlying native HID handle is currently open |
| `close()` | `() => void` | Closes the handle; **idempotent** (safe to call multiple times) |
| `getInfo()` | `() => NativeDeviceStrings` | Reads live USB strings `{ manufacturer, product, serialNumber }`; throws `Error` if closed |
| `getReportDescriptor()` | `() => Buffer` | Reads the device's raw HID Report Descriptor bytes (up to 4096B); throws `Error` if closed or unsupported |
| `write(data)` | `(data: ReportInput) => number` | Converts via `toBuffer(data)` and writes raw HID report synchronously; returns bytes written; throws `RangeError` if empty, `Error` if closed or write fails |
| `writeAsync(data)` | `(data: ReportInput) => Promise<number>` | Writes raw HID report asynchronously on the libuv worker pool (`Napi::AsyncWorker`) without blocking the event loop |
| `writeReport(payload, opts?)` | `(payload: ReportInput, opts?: ReportFormatOptions) => number` | Formats `payload` via `formatReport()` using `device.profile` defaults (overridable via `opts`) and writes synchronously |
| `writeReportAsync(payload, opts?)` | `(payload: ReportInput, opts?: ReportFormatOptions) => Promise<number>` | Async version of `writeReport()` returning `Promise<number>` |
| `read(maxLength?, timeoutMs?)` | `(maxLength = 64, timeoutMs = 1000) => Buffer` | Synchronous read with timeout (`maxLength` clamped to `1..65536`). Returns an **empty `Buffer` (length `0`) on timeout**; throws `Error` on disconnect or closed handle |
| `readAsync(maxLength?, timeoutMs?)` | `(maxLength = 64, timeoutMs = 1000) => Promise<Buffer>` | Asynchronous read on libuv worker pool; resolves to empty `Buffer` on timeout, rejects with `Error` on disconnect/closed |
| `sendFeatureReport(data)` | `(data: ReportInput) => number` | Sends a HID Feature Report (first byte = Report ID), returns bytes written |
| `getFeatureReport(reportId, length?)` | `(reportId: number, length = 64) => Buffer` | Reads a HID Feature Report for `reportId` (`0..255`), returning the received bytes |
| `setNonBlocking(enabled)` | `(enabled: boolean) => void` | Toggles non-blocking reads on the underlying `hidapi` handle |
| `startReading(opts?)` | `(opts?: ReadLoopOptions) => this` | Starts continuous non-blocking `readAsync` loop (defaults `{ maxLength: 64, timeoutMs: 100 }`, idempotent; auto-starts on first `'data'` listener) |
| `stopReading()` | `() => this` | Stops the continuous read loop |
| `pause()` / `resume()` | `() => this` | Pauses or resumes continuous reading |
| `isReading()` | `() => boolean` | Returns `true` while the continuous read loop is active |
| `request(payload, opts?)` | `(payload: ReportInput, opts?: RequestOptions) => Promise<Buffer>` | Serialized FIFO write-then-read round-trip (`{ timeoutMs, maxLength, match, reportId, reportSize, pad, raw }`); safely cooperates with an active read loop |
| `[Symbol.asyncIterator]()` | `() => AsyncIterableIterator<Buffer>` | Enables `for await (const report of dev)` streaming; automatically cleans up on `break`, `return`, or `close()` |
| `[Symbol.dispose]()` | `() => void` | Calls `this.close()` when runtime supports `Symbol.dispose` (enables `using dev = openDevice(...)`) |

### `HidDevice` Events

| Event | Listener Signature | Description |
| --- | --- | --- |
| `'data'` | `(report: Buffer) => void` | Emitted for every non-empty incoming HID report (adding a listener auto-starts reading when open and not paused) |
| `'error'` | `(err: Error) => void` | Emitted if the background read loop encounters an I/O or disconnect error |
| `'close'` | `() => void` | Emitted once when `close()` closes the device handle |

---

## 3. Board Profiles & Report Framing

### `BUILT_IN_PROFILES`

Read-only built-in profile table (automatically registered at startup):

| Profile ID | Name (`name`) | `vendorId` | `productId` | `reportSize` | `reportId` | `padReports` |
| --- | --- | --- | --- | --- | --- | --- |
| `generic` | Generic USB HID Device | — | — | `64` | `0` | `true` |
| `sabbat-hmi` | Sabbat HMI Companion Display | `0x264a` | `0x232a` | `64` | `0` | `true` |
| `stm32-hid` | STM32 Custom HID | `0x0483` | — | `64` | `0` | `true` |
| `esp32-hid` | ESP32-S2/S3 USB HID | `0x303a` | — | `64` | `0` | `true` |
| `rp2040-hid` | Raspberry Pi Pico / RP2040 HID | `0x2e8a` | — | `64` | `0` | `true` |
| `linux-gadget-hid` | Linux ConfigFS USB HID Gadget (MaixCAM2/PineaCAM/RPi) | — | — | `64` | `0` | `false` |

### Profile Registry Functions

- **`registerProfile(profile)`**: `(profile: Partial<BoardProfile> & { id: string }) => BoardProfile`
  Registers or updates a board profile. Defaults: `reportSize = 64`, `reportId = 0`, `padReports = true`, `name = id`. Throws `TypeError` for invalid `id`, `RangeError` for `reportSize < 1`.
- **`getProfile(id)`**: `(id: string) => BoardProfile | null`
  Returns a copy of the registered profile, or `null` if unknown.
- **`listProfiles()`**: `() => BoardProfile[]`
  Returns copies of all registered board profiles.
- **`matchDeviceToProfile(deviceInfo)`**: `(deviceInfo: Partial<EnumeratedHidDevice>) => BoardProfile`
  Scores registered profiles (`productId` +20, `vendorId` +10, `usagePage` +5, `usage` +5, `interfaceNumber` +3); if no descriptor rule matches, checks `manufacturer`/`product` for Linux Gadget keywords (`linux`, `gadget`, `configfs`, `maixcam`, `pineacam`, `sipeed`) to match `linux-gadget-hid`; otherwise falls back to `generic`.

### Binary & Framing Utilities

- **`toBuffer(data)`**: `(data: Buffer | Uint8Array | number[] | string) => Buffer`
  Normalizes `Buffer`, `Uint8Array`, `0..255` byte array, or UTF-8 string into a `Buffer`. Throws `TypeError` on invalid input.
- **`formatReport(payload, options?)`**: `(payload: BinaryInput, options?: ReportFormatOptions) => Buffer`
  Defaults: `{ reportId: 0, reportSize: 64, pad: true }`. Prepends a 1-byte Report ID when `reportId` is `0..255` (omit by passing `null` or `false`), zero-pads body to `reportSize` when `pad: true`, and throws `RangeError` if `payload.length > reportSize`.
- **`chunkPayload(payload, options?)`**: `(payload: BinaryInput, options?: ReportFormatOptions) => Buffer[]`
  Splits arbitrary payloads into fixed-size report frames (works with 6B, 8B, 64B, 512B, etc.). Empty input still produces 1 empty frame.

```js
const { chunkPayload } = require('hid-handle');

const frames = chunkPayload(Buffer.alloc(20, 0xab), {
  reportId: 0x00,
  reportSize: 8,
  pad: true,
});
// frames.length === 3, each 9 bytes (1B reportId + 8B payload)
```

---

## 4. `DeviceMonitor` Hotplug Watcher

Extends `node:events` `EventEmitter` and emits `'attach'` / `'detach'` events by diffing `enumerateDevices()` on a configurable interval.

### Constructor

```ts
new DeviceMonitor(options?: {
  filter?: DeviceFilter | null;               // default: null (watch all HID devices)
  intervalMs?: number;                        // default: 1000 (minimum 20, else RangeError)
  enumerateFn?: () => EnumeratedHidDevice[];  // optional custom enumerator for testing
  unref?: boolean;                            // default: true (timer.unref() won't block exit)
  emitInitial?: boolean;                      // default: false (emit 'attach' for pre-existing devices on start)
})
```

### Methods

| Method | Signature | Description |
| --- | --- | --- |
| `start()` | `() => this` | Starts polling (idempotent; runs initial `pollNow(emitInitial)` immediately) |
| `stop()` | `() => this` | Stops polling timer (idempotent) |
| `isRunning()` | `() => boolean` | Returns `true` while active |
| `pollNow(emitEvents?)` | `(emitEvents = true) => EnumeratedHidDevice[]` | Executes one enumeration + diff pass and returns current matching devices |
| `getConnectedDevices()` | `() => EnumeratedHidDevice[]` | Returns snapshot of currently tracked matching devices |

### Events

| Event | Listener Signature | Description |
| --- | --- | --- |
| `'attach'` | `(device: EnumeratedHidDevice) => void` | Fired when a new `device.path` appears |
| `'detach'` | `(device: EnumeratedHidDevice) => void` | Fired when a tracked `device.path` disconnects |
| `'error'` | `(err: Error) => void` | Fired if enumeration throws and an `'error'` listener is attached |

---

## 5. Low-Level Native Binding (`NativeHidDevice` / `loadBinding`)

### Binding Loaders

- **`loadBinding()`** / **`getBinding()`**: Synchronously loads and caches `hidhandle.node` via `node-gyp-build(__dirname)` (resolves `prebuilds/`, `build/Release/`, and `build/Debug/`). Throws an actionable error with `npm run build` instructions and `.cause` if not compiled.

### `NativeHidDevice` (`Napi::ObjectWrap`)

Exposed on `loadBinding().NativeHidDevice`. Direct `new NativeHidDevice()` is disallowed (`TypeError`):

- **Static factories**:
  - `NativeHidDevice.openByPath(path: string): NativeHidDevice` — requires non-empty string; throws `Error` with `hid_error(NULL)` on failure.
  - `NativeHidDevice.open(vendorId: number, productId: number, serialNumber?: string): NativeHidDevice` — requires `0x0001..0xFFFF` (**wildcard `0x0000` is rejected with `RangeError`**); converts optional UTF-8 `serialNumber` to platform `wchar_t` (UTF-16 on Windows, UTF-32 on macOS/Linux).
- **Instance methods** (guarded by per-handle `std::mutex` + `shared_ptr<DeviceHandleState>`; automatically closed via `napi_add_env_cleanup_hook` before `hid_exit()`):
  - `isOpen(): boolean`
  - `close(): void`
  - `write(data: Buffer | Uint8Array): number`
  - `writeAsync(data: Buffer | Uint8Array): Promise<number>`
  - `read(maxLength?: number, timeoutMs?: number): Buffer` (defaults `64`, `1000`; empty `Buffer` on timeout)
  - `readAsync(maxLength?: number, timeoutMs?: number): Promise<Buffer>`
  - `sendFeatureReport(data: Buffer | Uint8Array): number`
  - `getFeatureReport(reportId: number, length?: number): Buffer` (default `64`)
  - `setNonBlocking(nonblock: boolean): void`
  - `getDeviceInfo(): { manufacturer: string; product: string; serialNumber: string }`
  - `getReportDescriptor(): Buffer`

---

## 5.5 Zero-Code CLI (`npx hid-handle`)

Installed automatically via `"bin": { "hid-handle": "./bin/hid-handle.js" }` (all subcommands support `--json`):

| Command | Description |
| --- | --- |
| `hid-handle list [--vid 0x..] [--pid 0x..] [--profile <id>] [--json]` | Enumerate connected USB HID boards with VID:PID, interface, usagePage, matched profile, and OS path |
| `hid-handle profiles [--json]` | List all built-in board profiles (`BUILT_IN_PROFILES`) |
| `hid-handle watch [--vid 0x..] [--pid 0x..] [--profile <id>] [--interval 500] [--json]` | Stream live `[ATTACH]` / `[DETACH]` hotplug events until Ctrl+C |
| `hid-handle probe (<path> \| --vid 0x.. --pid 0x.. [--serial <sn>]) [--profile <id>] [--descriptor] [--send "01 02"] [--read] [--raw] [--timeout 1000] [--report-size 64] [--json]` | Open a board, display device info, optional hex dump of `getReportDescriptor()`, and optional write/read probe |
| `hid-handle --version` / `--help` | Show CLI version or usage help |

---

## 6. Legacy Sabbat HMI Compatibility API

All 20 original Sabbat HMI companion display exports (`0x264a:0x232a`) and top-level helpers remain **100% backwards-compatible** with wire-protocol parity.

### Top-Level Helpers

- **`HidHandle(): Promise<HidHandleBinding>`**: Backwards-compatible async accessor resolving to the cached native binding.
- **`initHidHandle(vid?, pid?): number`**: Probes/configures the legacy HMI VID/PID (defaults `0x264a, 0x232a`); returns `0` on success or negative error code (`0x0000` wildcard returns `-1`).

### Legacy Native Exports (`HidHandleBinding`)

| Export | Signature | Description |
| --- | --- | --- |
| `hid_init_handle` / `initHidHandle` | `(vid?: number, pid?: number) => number` | Probe/configure legacy HMI VID/PID (`0` or `-1`) |
| `get_device_info` | `() => DeviceInfo` | Read `{ manufact, product, serial_num, indexed }` (cross-platform UTF-8 safe) |
| `hid_write_file_handle` | `(localFilePath, remoteFileName, fileType) => number` | Synchronously stream a local file to the HMI display |
| `hid_write_file_async_handle` | `(localFilePath, remoteFileName, fileType) => Promise<number>` | Async (`AsyncWorker`) file transfer |
| `hid_write_buff_handle` | `(buffer: string \| Buffer, length, fileType) => number` | Send raw buffer (length safely clamped to buffer size) |
| `hid_io_control_handle` | `(cmd, target, data, dataLen) => number` | Send HMI IO control command (bounded ACK retries) |
| `hmi_send_wifi_info_handle` | `(wifiName, wifiPassword) => number` | Synchronously send Wi-Fi credentials |
| `hmi_send_wifi_info_async_handle` | `(wifiName, wifiPassword) => Promise<number>` | Async (`AsyncWorker`) Wi-Fi credentials push |
| `generate_ui_handle` | `(elements: ObjAttr[], pkgPath, wifiName, wifiPwd) => number` | Pack UI elements & assets into `hmi_res.hbin` |
| `hmi_unpacket_file_handle` | `(filepath, outPath) => number` | Unpack `hmi_res.hbin` safely (rejects path traversal) |
| `hmi_update_screen_data` | `(elemId, data, dataLen?) => number` | Update text of a single screen element |
| `hmi_batch_update_screen_data` | `(elements: ObjAttr[]) => number` | Synchronously batch-update screen elements |
| `update_screen_data_async` | `(elements: ObjAttr[]) => Promise<number>` | Async (`AsyncWorker`) batch update |
| `hmi_page_update_elem_var_handle` | `() => number` | Demo: update memory/CPU/net/disk element variables |
| `hmi_update_obj_var_handle` | `() => number` | Demo: update default variable element |
| `format_device_handle` | `() => number` | Format/clear files on the HMI device |
| `hmi_create_obj_test_handle` | `() => number` | Internal test: create sample label object |
| `test_fresh_handle` | `() => number` | Internal test: progress PNG bundle test (placeholder values) |
| `test_handle` | `() => number` | Sync smoke check, returns `0` |
| `testAsync` | `() => Promise<string>` | Async `AsyncWorker` smoke check, resolves `"Async operation completed"` |

---

## 7. Core TypeScript Interfaces

Full declarations live in [`index.d.ts`](../index.d.ts):

```ts
export interface EnumeratedHidDevice {
  path: string;
  vendorId: number;
  productId: number;
  serialNumber: string;
  releaseNumber: number;
  manufacturer: string;
  product: string;
  usagePage: number;
  usage: number;
  interfaceNumber: number;
}

export interface BoardProfile {
  id: string;
  name: string;
  vendorId?: number;
  productId?: number;
  usagePage?: number;
  usage?: number;
  interfaceNumber?: number;
  reportSize: number;
  reportId: number | null | false;
  padReports: boolean;
}

export interface DeviceFilter {
  path?: string;
  vendorId?: number;
  productId?: number;
  serialNumber?: string;
  usagePage?: number;
  usage?: number;
  interfaceNumber?: number;
  manufacturer?: string | RegExp;
  product?: string | RegExp;
  profile?: string | BoardProfile;
}

export type BinaryInput = Buffer | Uint8Array | number[] | string;
```
