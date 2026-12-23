# Migration Guide (`v1.25.x` -> `v1.27.0`)

**English** | [简体中文](migration.zh-CN.md)

> Guide for upgrading existing `hid-handle` (`v1.25.x` and earlier) projects to the universal multi-board `v1.27.0` release.
>
> Related docs: [README](../README.md) | [API Reference](./api.md) | [Board Adaptation Guide](./board-adaptation.md)

---

## 1. Backwards Compatibility Guarantees

Upgrading to `v1.27.0` keeps existing Sabbat HMI code working **without breaking changes**:

- `const { HidHandle } = require('hid-handle'); const api = await HidHandle();` is preserved.
- All **20** original N-API exports remain intact with identical names and argument order (`hid_init_handle`, `get_device_info`, `hid_write_file_handle`, `hid_write_file_async_handle`, `hid_write_buff_handle`, `hid_io_control_handle`, `hmi_send_wifi_info_handle`, `hmi_send_wifi_info_async_handle`, `generate_ui_handle`, `hmi_page_update_elem_var_handle`, `hmi_unpacket_file_handle`, `hmi_update_obj_var_handle`, `hmi_update_screen_data`, `hmi_batch_update_screen_data`, `update_screen_data_async`, `hmi_create_obj_test_handle`, `test_handle`, `testAsync`, `format_device_handle`, `test_fresh_handle`).
- Embedded HMI firmware wire protocols — including the binary `.hbin` struct layout (`obj_attr_t`, `#pragma pack(push, 4)`) and control command byte order — are strictly preserved.

---

## 2. Recommended Migration: `await HidHandle()` -> `openDevice()` / `HidDevice`

### Legacy Pattern (`v1.25.x` — single global handle, fixed VID/PID)

```js
const { HidHandle } = require('hid-handle');

async function oldUsage() {
  const hid = await HidHandle();
  const status = hid.hid_init_handle();
  if (status !== 0) {
    throw new Error('HMI device not found');
  }
  const info = hid.get_device_info();
  console.log(info.manufact, info.product);
  await hid.update_screen_data_async([{ obj_id: 1, obj_type: 1, obj_data: '42%' }]);
}
```

### Modern Pattern (`v1.27.0`)

1. **For legacy Sabbat HMI protocol calls** (UI `.hbin` packing, batch screen updates), switch to synchronous `loadBinding()` + `initHidHandle(vid?, pid?)`:
   ```js
   const { loadBinding, initHidHandle } = require('hid-handle');

   if (initHidHandle(0x264a, 0x232a) === 0) {
     const hmi = loadBinding();
     await hmi.update_screen_data_async([{ obj_id: 1, obj_type: 1, obj_data: '42%' }]);
   }
   ```
2. **For any USB HID board (STM32 / ESP32 / RP2040 / Linux Gadget / custom boards) or multi-device apps**, migrate to the universal `enumerateDevices`, `openDevice`, `HidDevice`, and `DeviceMonitor` APIs:
   ```js
   const { enumerateDevices, openDevice, DeviceMonitor } = require('hid-handle');

   // 1) Discover boards
   const devices = enumerateDevices({ profile: 'stm32-hid' });
   console.log(devices);

   // 2) Open an isolated handle (supports multiple boards at once)
   const dev = openDevice({ vendorId: 0x0483, productId: 0x5750 });
   try {
     await dev.writeReportAsync([0x01, 0x02, 0x03]);
     const data = await dev.readAsync(64, 1000);
     console.log('Received:', data);
   } finally {
     dev.close();
   }

   // 3) Watch hotplug events
   const monitor = new DeviceMonitor({ filter: { vendorId: 0x0483 }, intervalMs: 1000 });
   monitor.on('attach', (d) => console.log('Attached:', d.path));
   monitor.on('detach', (d) => console.log('Detached:', d.path));
   monitor.start();
   ```

---

## 3. Notable Behavioral Improvements & Safety Changes

| Area | `v1.25.x` Behavior | `v1.27.0` Behavior | Migration Impact |
| --- | --- | --- | --- |
| **Node.js requirement** | EOL Node 14 CI, `node-addon-api ^5` | **`Node.js >= 18.0.0`**, N-API v8, `node-addon-api ^8.3.0`, C++17 | Ensure Node 18 / 20 / 22 / 24 |
| **Cross-platform builds** | Failed on macOS/Linux (`<windows.h>`, `strcpy_s`, invalid `-exceptions`) | Clean zero-warning builds on **macOS (arm64/x64), Linux (libusb/hidraw), Windows** | Native addon now compiles out of the box on all 3 OSes |
| **True async Promises** | `*Async` methods ran **synchronously** on the main V8 thread and both threw and rejected `null` | Real **`Napi::AsyncWorker`** pool execution; rejects cleanly with a standard `Error` | Event loop never freezes; handle errors via standard `try/catch` around `await` |
| **Disconnect / timeout handling** | `while (a_packet.err_code)` ignored failed reads and **hung forever** | Bounded ACK retries (20 × 100ms); returns error cleanly on disconnect/timeout | Unplugging a board no longer freezes the Node process |
| **Wildcard `0x0000` rejected** | Passing `(0, 0)` allowed `hid_open(0, 0)` to open a random system keyboard/mouse | `NativeHidDevice.open()` throws `RangeError` and `hid_init_handle(0, 0)` returns `-1` | Use `enumerateDevices()` to scan all devices; pass non-zero VID/PID or explicit `path` to open |
| **Memory & input safety** | Missing/wrong args crashed; `hmi_update_screen_data` ran `delete[]` on a stack array | Strict JS argument validation (`TypeError`/`RangeError`); fixed stack `delete[]`, list UAF, buffer overflows, leaks | Invalid inputs now throw clean JS errors instead of crashing |
| **Dead code removed** | `main.js` exported unused `setDriverType`; unused `string-random` dependency | Removed `setDriverType` and `string-random`; loads via `bindings('hidhandle')` | Remove any no-op `setDriverType(...)` calls |
| **npm package size** | Shipped **28.4 MB** tarball (`.abs`, `.hbin`, fonts, `.idea`, `.vscode`) | Strict `files` whitelist: **~150–180 kB** tarball (**>99% smaller**) | Much faster `npm install` with zero junk or leaked test files |
| **TypeScript support** | No `.d.ts` declarations | Bundled [`index.d.ts`](../index.d.ts) covering all universal + legacy exports | Full IDE autocomplete and type checking out of the box |

---

## 4. Upgrade Checklist

1. Ensure Node.js is `>= 18.0.0` (Node 20 LTS or Node 22 LTS recommended).
2. Run `npm install` (or `npm run build`) and verify with `npm test`.
3. If your error handlers checked `err === null` for `*Async` rejections, update them to handle standard `Error` instances.
4. If you previously probed for any connected HID device via `hid_init_handle(0, 0)`, replace it with `enumerateDevices().length > 0`.
5. To onboard a new microcontroller or Linux USB Gadget board, see the [Board Adaptation Guide](./board-adaptation.md).
