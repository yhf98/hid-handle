# Board Adaptation & Troubleshooting Guide

**English** | [简体中文](board-adaptation.zh-CN.md)

> Practical guide for onboarding any USB HID board (microcontrollers or embedded Linux USB Gadgets) with `hid-handle v1.27.0`, plus macOS, Linux, and Windows permissions and report-framing troubleshooting.
>
> Related docs: [README](../README.md) | [API Reference](./api.md) | [Migration Guide](./migration.md)

---

## 1. Onboarding Any New Board in 4 Steps

### Step 1: Enumerate and Inspect Descriptors

Connect your board via a USB data cable and run [`examples/list-devices.js`](../examples/list-devices.js):

```bash
node examples/list-devices.js
# Or filter by Vendor ID (e.g., STM32 = 0x0483)
node examples/list-devices.js --vid 0x0483
```

Note these 5 descriptor fields from the output:
- **`vendorId` / `productId`**: USB VID / PID in hex.
- **`interfaceNumber`**: USB interface index on composite devices (e.g., CDC serial + HID).
- **`usagePage` / `usage`**: HID usage page & usage (custom Vendor HID typically uses `0xff00`–`0xffff`; keyboards use `0x01`/`0x06`, mice `0x01`/`0x02`).
- **`path`**: OS-unique HID path, ideal for composite interfaces or opening multiple identical boards simultaneously.

### Step 2: Pick or Register a `BoardProfile`

Use a built-in profile (`stm32-hid`, `esp32-hid`, `rp2040-hid`, `linux-gadget-hid`, `sabbat-hmi`, `generic`) or register a custom profile via `registerProfile()`:

```js
const { registerProfile, openDevice } = require('hid-handle');

registerProfile({
  id: 'my-sensor-board',
  name: 'Custom Vendor HID Sensor Board',
  vendorId: 0x1209,
  productId: 0x0001,
  usagePage: 0xff00,       // target Vendor-Defined HID interface
  reportSize: 64,          // firmware payload length per report (excluding reportId)
  reportId: 0x00,          // 0x00 for unnumbered reports, or specific 1..255 ID
  padReports: true,        // zero-pad payloads to reportSize
});

const dev = openDevice({ profile: 'my-sensor-board' });
```

### Step 3: Handle Composite Devices & Multi-Board Concurrency

Composite boards often expose multiple interfaces (CDC + Keyboard + Vendor HID). Opening only by `(vendorId, productId)` may pick the wrong interface:

1. **Select by `usagePage` / `interfaceNumber`**:
   ```js
   const dev = openDevice({
     vendorId: 0x303a,
     productId: 0x4001,
     usagePage: 0xff00,
     interfaceNumber: 2,
   });
   ```
2. **Open multiple identical boards concurrently** by enumerating their distinct `path` (or `serialNumber`) values — each `HidDevice` owns an independent native handle and mutex:
   ```js
   const { enumerateDevices, openDevice } = require('hid-handle');

   const boards = enumerateDevices({ vendorId: 0x0483, usagePage: 0xff00 })
     .map((info) => openDevice({ path: info.path }));

   await Promise.all(boards.map((b, idx) => b.writeReportAsync([0x01, idx])));
   boards.forEach((b) => b.close());
   ```

### Step 4: Configure `reportId`, `reportSize` & Multi-Frame Chunking (`chunkPayload`)

Firmware report sizes vary widely (**6B, 8B, 64B, 512B**):
- **Single report**: `dev.writeReport(payload)` / `await dev.writeReportAsync(payload)` applies `dev.profile` defaults (or per-call overrides).
- **Multi-frame payloads**: use `chunkPayload()` to split arbitrary data into fixed-size HID frames:

```js
const { openDevice, chunkPayload } = require('hid-handle');

const dev = openDevice({ profile: 'stm32-hid' });
const frames = chunkPayload(Buffer.from('Hello multi-packet HID payload!'), {
  reportId: 0x00,
  reportSize: 64, // adjust to 6, 8, 64, or 512 per your firmware descriptor
  pad: true,
});

for (const frame of frames) {
  await dev.writeAsync(frame);
}
dev.close();
```

---

## 2. Board-Specific Recipes

### STM32 Custom HID (`stm32-hid`, VID `0x0483`)

STM32CubeMX `CUSTOM_HID` projects commonly use VID `0x0483`, PID `0x5750`, and 64-byte unnumbered reports (`USBD_CUSTOMHID_OUTREPORT_BUF_SIZE = 64`):

```js
const { openDevice } = require('hid-handle');

async function main() {
  const dev = openDevice({ profile: 'stm32-hid', productId: 0x5750 });
  try {
    // Prepends reportId=0x00 and pads to 65 bytes (1B reportId + 64B payload)
    await dev.writeReportAsync([0x01, 0x02, 0x03]);
    const reply = await dev.readAsync(64, 1000);
    console.log('STM32 reply:', reply.toString('hex'));
  } finally {
    dev.close();
  }
}
main();
```

### ESP32-S2 / ESP32-S3 TinyUSB HID (`esp32-hid`, VID `0x303a`)

ESP-IDF / Arduino-ESP32 TinyUSB composite firmware often exposes CDC + Generic IN/OUT HID. Filter by `usagePage: 0xff00` (TinyUSB `TUD_HID_REPORT_DESC_GENERIC_INOUT` default) or `interfaceNumber`:

```js
const { openDevice } = require('hid-handle');

const dev = openDevice({
  profile: 'esp32-hid',
  usagePage: 0xff00,
});
await dev.writeReportAsync(Buffer.from('PING'), { reportId: 0x00, reportSize: 64, pad: true });
const pong = await dev.readAsync(64, 500);
dev.close();
```

> If your TinyUSB descriptor declares a numbered Report ID (e.g., `HID_REPORT_ID(1)`), pass `{ reportId: 1 }`.

### Raspberry Pi Pico / RP2040 (`rp2040-hid`, VID `0x2e8a`)

Pico SDK / CircuitPython / TinyUSB HID boards typically expose VID `0x2e8a` with 64-byte reports:

```js
const { openDevice } = require('hid-handle');

const dev = openDevice({ profile: 'rp2040-hid', usagePage: 0xff00 });
await dev.writeReportAsync([0xaa, 0x55, 0x01]);
const resp = await dev.readAsync(64, 1000);
dev.close();
```

### Linux ConfigFS USB HID Gadget (`linux-gadget-hid` — MaixCAM2 / PineaCAM / Raspberry Pi)

Embedded Linux boards exposing USB HID via ConfigFS (`/sys/kernel/config/usb_gadget` or MaixCAM2/PineaCAM's `/etc/configfs/usb_gadget/g1/functions/hid.GS*`) require attention to **`report_length`** and **Usage Page**:

- **`report_length` differences**:
  - Custom Vendor HID gadgets typically configure `report_length = 64` (bidirectional interrupt IN/OUT, never exclusively locked by macOS/Windows).
  - Standard Boot Keyboard gadgets use an **8-byte** descriptor, though some stock board scripts (such as MaixCAM2 / PineaCAM `usb-gadget.sh`) set `hid.GS0/report_length = 6` (transferring 8-byte keyboard reports as 6+2 byte USB packets).
  - The built-in `linux-gadget-hid` profile sets `padReports: false` so you control exact lengths; pass explicit `reportSize` (`6`, `8`, or `64`) and `pad: true` when your gadget expects fixed-size frames.
- **Avoid OS keyboard seizure**: If your gadget emulates a standard keyboard/mouse (`usagePage = 0x01`), macOS and Windows treat it as an exclusive OS input device. For custom Node.js bidirectional I/O, add a **Vendor-Defined (`0xFF00`)** ConfigFS HID function (`report_length = 64`).

```js
const { registerProfile, openDevice, chunkPayload } = require('hid-handle');

registerProfile({
  id: 'pineacam-vendor-hid',
  name: 'PineaCAM / MaixCAM2 Vendor HID Gadget',
  vendorId: 0x359f,
  productId: 0x2200,
  usagePage: 0xff00,
  reportSize: 64,
  reportId: 0x00,
  padReports: false,
});

const dev = openDevice({ profile: 'pineacam-vendor-hid' });
for (const frame of chunkPayload(Buffer.from('CMD:PING'), { reportId: 0x00, reportSize: 64, pad: false })) {
  await dev.writeAsync(frame);
}
dev.close();
```

### Legacy Sabbat HMI Display (`sabbat-hmi`, `0x264a:0x232a`)

- Existing HMI protocol calls (`update_screen_data_async`, `generate_ui_handle`, `hid_write_file_async_handle`, etc.) remain 100% intact via `loadBinding()` or `await HidHandle()`.
- You can also monitor or inspect raw reports with `openDevice({ profile: 'sabbat-hmi' })` and `new DeviceMonitor({ filter: { profile: 'sabbat-hmi' } })`.

---

## 3. OS Permissions & Driver Troubleshooting

### Linux: Default `hidraw` Backend & Non-Root `/dev/hidraw*` Access (`udev` Rules)

Starting with `v1.28.0`, the default Linux native target (`hidhandle`) uses **`hidraw`** (`hidapi/linux/hid.c` + `-ludev`), matching modern `node-hid` and avoiding kernel driver detach conflicts (an optional `hidhandle_libusb` target remains available in `binding.gyp` if you specifically require libusb).

By default Linux restricts `/dev/hidraw*` and libusb nodes to `root`, causing `Permission denied`.

1. Create `/etc/udev/rules.d/99-hid-handle.rules` (replace VID/PID with your board's values):
   ```udev
   # STM32 Custom HID (hidraw + libusb)
   KERNEL=="hidraw*", ATTRS{idVendor}=="0483", MODE="0660", GROUP="plugdev", TAG+="uaccess"
   SUBSYSTEM=="usb", ATTRS{idVendor}=="0483", MODE="0660", GROUP="plugdev", TAG+="uaccess"

   # ESP32-S2/S3 TinyUSB HID
   KERNEL=="hidraw*", ATTRS{idVendor}=="303a", MODE="0660", GROUP="plugdev", TAG+="uaccess"
   SUBSYSTEM=="usb", ATTRS{idVendor}=="303a", MODE="0660", GROUP="plugdev", TAG+="uaccess"

   # Raspberry Pi Pico / RP2040
   KERNEL=="hidraw*", ATTRS{idVendor}=="2e8a", MODE="0660", GROUP="plugdev", TAG+="uaccess"
   SUBSYSTEM=="usb", ATTRS{idVendor}=="2e8a", MODE="0660", GROUP="plugdev", TAG+="uaccess"

   # Sabbat HMI (0x264a:0x232a)
   KERNEL=="hidraw*", ATTRS{idVendor}=="264a", ATTRS{idProduct}=="232a", MODE="0660", GROUP="plugdev", TAG+="uaccess"
   SUBSYSTEM=="usb", ATTRS{idVendor}=="264a", ATTRS{idProduct}=="232a", MODE="0660", GROUP="plugdev", TAG+="uaccess"
   ```
2. Reload udev rules and replug the board:
   ```bash
   sudo udevadm control --reload-rules
   sudo udevadm trigger
   sudo usermod -aG plugdev "$USER"
   ```
3. **Build prerequisites (Ubuntu/Debian)**:
   ```bash
   sudo apt-get install -y build-essential python3 libudev-dev libusb-1.0-0-dev
   ```

### macOS: Input Monitoring & IOKit Exclusive Keyboard/Mouse Lock

- **IOKit exclusive seizure**: macOS IOKit exclusively seizes standard HID keyboards (`usagePage=0x01, usage=0x06`) and certain pointing devices for security, preventing user-space apps from reading/writing raw reports on those interfaces. Always use a **Vendor-Defined Usage Page (`0xFF00`–`0xFFFF`)** in custom board firmware so macOS allows direct access without restrictions.
- **Input Monitoring permission**: If opening a human-interface collection fails with a permission error, grant **System Settings -> Privacy & Security -> Input Monitoring** to your terminal/IDE host app and restart it.
- **Apple Silicon builds**: Requires Xcode Command Line Tools (`xcode-select --install`); targets macOS `>= 11.0` (arm64 / x64).

### Windows: Built-in HID Driver & Report ID Prefix Quirk

- **Do NOT use Zadig / WinUSB**: `hidapi` talks through Windows' native `hid.dll` + `setupapi.lib`. Replacing the HID driver with WinUSB hides the device from `enumerateDevices()`.
- **Mandatory leading Report ID byte**:
  - Windows `hid_write()` **always requires** byte `0` of the buffer to be the Report ID.
  - When a device uses **unnumbered reports** (no Report ID in its descriptor), you MUST prepend `0x00` (e.g., pass 65 bytes `[0x00, ...64 payload bytes]` for a 64-byte report); Windows strips the `0x00` before sending over USB.
  - **Best practice**: Always use `dev.writeReport(payload)` or `formatReport(payload, { reportId: 0, reportSize: 64, pad: true })` so Report ID prefixing and exact-length padding work identically across Windows, macOS, and Linux.
- **System keyboard/mouse collections**: Windows also restricts raw user-space access to top-level system keyboard/mouse collections; use Vendor-Defined (`0xFF00`) for custom data channels.

---

## 4. Quick Diagnostic Commands

```bash
# 1. Zero-code CLI (installed via `npx hid-handle`)
npx hid-handle list --json
npx hid-handle profiles
npx hid-handle watch --vid 0x0483
npx hid-handle probe --vid 0x0483 --pid 0x5750 --descriptor --send "01 02 03 04" --read

# 2. Or run the repository example scripts directly
node examples/list-devices.js
node examples/watch-devices.js
HID_VID=0x0483 HID_PID=0x5750 node examples/generic-hid.js
```
