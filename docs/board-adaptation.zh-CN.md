# 多板端适配与排障指南 (Board Adaptation Guide)

[English](board-adaptation.md) | **简体中文**

> 本文档说明如何将 `hid-handle`（v1.27.0）快速适配到任意 USB HID 开发板（MCU 或嵌入式 Linux USB Gadget），并覆盖 macOS / Linux / Windows 常见权限与报告格式陷阱。
>
> 相关文档：[README](../README.zh-CN.md) | [API 参考手册](./api.zh-CN.md) | [升级迁移指南](./migration.zh-CN.md)

---

## 1. 四步接入任意新开发板

### 第一步：连接板子并枚举描述符

先用仓库自带的 [`examples/list-devices.js`](../examples/list-devices.js) 查看主机识别到的全部 HID 接口：

```bash
node examples/list-devices.js
# 或按厂商 VID 过滤（例如 STM32 = 0x0483）
node examples/list-devices.js --vid 0x0483
```

重点记录输出中的 5 个关键字段：
- **`vendorId` / `productId`**：设备的 USB VID / PID（16 进制）。
- **`interfaceNumber`**：复合 USB 设备（例如 CDC 串口 + HID 同时存在）的接口号。
- **`usagePage` / `usage`**：HID 报告描述符的用途页与用途（自定义 Vendor HID 通常为 `0xff00`~`0xffff`，键盘为 `0x01`/`0x06`，鼠标为 `0x01`/`0x02`）。
- **`path`**：操作系统唯一的 HID 设备路径，最适合多接口或同款多板并发访问。

### 第二步：选择或注册 `BoardProfile`

如果开发板匹配内置 Profile（`stm32-hid`、`esp32-hid`、`rp2040-hid`、`linux-gadget-hid`、`sabbat-hmi`、`generic`），可直接按名称使用；如果是自有 VID/PID 或特殊包长，用 `registerProfile()` 注册：

```js
const { registerProfile, openDevice } = require('hid-handle');

registerProfile({
  id: 'my-sensor-board',
  name: 'Custom Vendor HID Sensor Board',
  vendorId: 0x1209,
  productId: 0x0001,
  usagePage: 0xff00,       // 精确锁定 Vendor-Defined 接口
  reportSize: 64,          // 固件单帧报告负载长度（不含 reportId）
  reportId: 0x00,          // 无编号报告传 0x00；若固件使用编号报告则填对应 ID
  padReports: true,        // 自动零填充至 reportSize
});

const dev = openDevice({ profile: 'my-sensor-board' });
```

### 第三步：处理复合 USB 设备与多板并发

很多开发板会同时暴露多个 USB 接口（如 WebUSB + CDC + Keyboard + Vendor HID）。直接按 `(vendorId, productId)` 打开可能会命中错误接口，建议：

1. **按 `usagePage` / `interfaceNumber` 精确定位**：
   ```js
   const dev = openDevice({
     vendorId: 0x303a,
     productId: 0x4001,
     usagePage: 0xff00,
     interfaceNumber: 2,
   });
   ```
2. **同款多块开发板并发打开**：先用 `enumerateDevices` 拿到所有 `path`，再逐个用 `openDevice({ path })` 或按 `serialNumber` 打开，每个 `HidDevice` 实例各自独立互不干扰：
   ```js
   const { enumerateDevices, openDevice } = require('hid-handle');

   const boards = enumerateDevices({ vendorId: 0x0483, usagePage: 0xff00 })
     .map((info) => openDevice({ path: info.path }));

   // 并行异步写入
   await Promise.all(boards.map((b, idx) => b.writeReportAsync([0x01, idx])));
   boards.forEach((b) => b.close());
   ```

### 第四步：配置 `reportId`、`reportSize` 与分片传输 (`chunkPayload`)

不同固件的 HID 报告长度可能是 **6B、8B、64B 或 512B**。
- 单帧发送：调用 `dev.writeReport(payload)` 或 `await dev.writeReportAsync(payload)`，会自动应用 `dev.profile` 的 `reportId`/`reportSize`/`padReports`（也可在调用时覆盖）。
- 任意长度数据分片发送：使用 `chunkPayload()`：

```js
const { openDevice, chunkPayload } = require('hid-handle');

const dev = openDevice({ profile: 'stm32-hid' });
const frames = chunkPayload(Buffer.from('Hello multi-packet HID payload!'), {
  reportId: 0x00,
  reportSize: 64, // 可按固件描述符改为 6 / 8 / 64 / 512
  pad: true,
});

for (const frame of frames) {
  await dev.writeAsync(frame);
}
dev.close();
```

---

## 2. 常见板端实战配方

### STM32 Custom HID (`stm32-hid`, VID `0x0483`)

STM32CubeMX 默认生成的 `CUSTOM_HID` 工程通常使用 VID `0x0483`、PID `0x5750`、64 字节固定长度无编号报告（`USBD_CUSTOMHID_OUTREPORT_BUF_SIZE = 64`）：

```js
const { openDevice } = require('hid-handle');

async function main() {
  const dev = openDevice({ profile: 'stm32-hid', productId: 0x5750 });
  try {
    // 自动前置 reportId=0x00 并零填充为 65 字节（1B reportId + 64B payload）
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

ESP-IDF / Arduino-ESP32 的 TinyUSB 复合设备常同时包含 CDC 串口与 Generic IN/OUT HID（或键盘/鼠标）。建议显式指定 `usagePage`（例如 TinyUSB `TUD_HID_REPORT_DESC_GENERIC_INOUT` 默认使用 `0xff00`）或 `interfaceNumber`：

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

> 若固件在 TinyUSB 描述符中声明了非零 Report ID（如 `HID_REPORT_ID(1)`），请传 `{ reportId: 1 }`。

### Raspberry Pi Pico / RP2040 (`rp2040-hid`, VID `0x2e8a`)

Pico SDK / CircuitPython / TinyUSB HID 设备通常使用 VID `0x2e8a`，默认 64 字节报告：

```js
const { openDevice } = require('hid-handle');

const dev = openDevice({ profile: 'rp2040-hid', usagePage: 0xff00 });
await dev.writeReportAsync([0xaa, 0x55, 0x01]);
const resp = await dev.readAsync(64, 1000);
dev.close();
```

### Linux ConfigFS USB HID Gadget (`linux-gadget-hid` — MaixCAM2 / PineaCAM / 树莓派)

嵌入式 Linux 板端通过 `/sys/kernel/config/usb_gadget`（或 MaixCAM2 / PineaCAM 的 `/etc/configfs/usb_gadget/g1/functions/hid.GS*`）模拟 USB HID 设备时，需特别注意 **`report_length` 配置**：

- **不同镜像的 `report_length` 差异**：
  - 自定义 Vendor HID Gadget 常配置 `report_length = 64`（双向中断端点，无 OS 独占限制，最适合主机通过 `hid-handle` 收发自定义二进制数据）。
  - 标准 Boot Keyboard Gadget 描述符通常为 **8 字节**，但部分板端脚本（如 MaixCAM2 / PineaCAM 原厂 `usb-gadget.sh`）将 `hid.GS0/report_length` 设为 **`6`**（通过 6+2 分包拼装 8 字节报告）。
  - 在 `hid-handle` 中，`linux-gadget-hid` 默认 `padReports: false`，便于精确控制字节长度；若需要固定长度分包，可在自定义 Profile 或 `chunkPayload` 中显式指定 `reportSize`（如 `6`、`8`、`64`）与 `pad: true`。
- **注意**：如果 Linux Gadget 模拟的是标准系统键盘/鼠标（`usagePage = 0x01`, `usage = 0x06`/`0x02`），macOS 和 Windows 会将其作为系统输入设备接管（详见下文 OS 权限说明）。若希望 Node.js 自由双向通信，建议在 ConfigFS 中新增一个 **Vendor-Defined (`0xFF00`)** HID function（例如 `hid.GS3`，`report_length = 64`）。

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

### 旧版 Sabbat HMI 副屏 (`sabbat-hmi`, `0x264a:0x232a`)

- 继续使用旧版高层接口（UI 打包、批量刷新、Wi-Fi 下发等）时，请直接调用 `loadBinding()` 或 `await HidHandle()`，无需修改现有业务代码。
- 若只需做底层原始报文化诊断或热插拔监听，也可使用 `openDevice({ profile: 'sabbat-hmi' })` 与 `new DeviceMonitor({ filter: { profile: 'sabbat-hmi' } })`。

---

## 3. 操作系统权限与驱动排障

### Linux：默认 `hidraw` 后端与非 root 访问 `/dev/hidraw*`（`udev` 规则）

从 `v1.28.0` 起，Linux 默认主目标（`hidhandle`）已切换为 **`hidraw`**（`hidapi/linux/hid.c` + `-ludev`），避免 `libusb` 卸载内核驱动引发的设备冲突（若确需 libusb，可在 `binding.gyp` 中选用 `hidhandle_libusb` 次目标）。

Linux 下普通用户默认没有 `/dev/hidraw*` 或 libusb 设备节点的读写权限，打开设备会报 `Permission denied`。

1. 新建 `/etc/udev/rules.d/99-hid-handle.rules`（将示例 VID/PID 替换为你的板端 ID）：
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
2. 重载规则并重新插拔 USB 线：
   ```bash
   sudo udevadm control --reload-rules
   sudo udevadm trigger
   sudo usermod -aG plugdev "$USER"
   ```
3. **编译依赖**：Ubuntu/Debian 编译原生模块需先安装：
   ```bash
   sudo apt-get install -y build-essential python3 libudev-dev libusb-1.0-0-dev
   ```

### macOS：输入监控权限与 IOKit 键盘/鼠标独占

- **键盘 / 鼠标独占限制**：macOS 的 IOKit 出于安全策略会**独占**标准 HID 键盘（`usagePage=0x01, usage=0x06`）和部分指针设备，普通进程调用 `openByPath` 打开键盘接口会失败或无法读取按键。**自定义板端固件请务必使用 Vendor-Defined Usage Page（`0xFF00`~`0xFFFF`）**，macOS 无需额外权限即可直接读写。
- **输入监控权限（Input Monitoring）**：若读取特定人机接口设备返回权限错误，请在 **系统设置 -> 隐私与安全性 -> 输入监控** 中勾选运行 Node 的终端应用（如 Terminal / iTerm2 / VS Code），然后重启终端。
- **Apple Silicon 编译**：要求安装 Xcode Command Line Tools（`xcode-select --install`），支持 macOS `>= 11.0`（arm64 / x64）。

### Windows：HID 驱动与首字节 Report ID 规则

- **无需 Zadig / WinUSB**：`hidapi` 在 Windows 上通过系统内置 `hid.dll` + `setupapi.lib` 访问标准 HID 设备，**不要**用 Zadig 把 HID 接口替换成 WinUSB，否则系统 HID 枚举将看不到该设备。
- **首字节 Report ID 规则（高频踩坑点）**：
  - `hidapi` 的 `hid_write()` 在 Windows 上**强制要求**缓冲区的第 0 字节为 Report ID。
  - 如果你的固件 HID 描述符**没有定义 Report ID**，必须在 payload 前额外补一个 `0x00` 字节（例如 64 字节报告需要传入 65 字节：`[0x00, ...64字节数据]`），Windows 驱动发送时会自动剥离该 `0x00` 字节。
  - **推荐做法**：始终使用 `dev.writeReport(payload)` / `formatReport(payload, { reportId: 0, reportSize: 64, pad: true })`，库会自动处理前置 Report ID 与定长零填充，避免在 Windows 上遇到 `hid_write` 返回 `-1`（`ERROR_INVALID_USER_BUFFER` / 参数长度不匹配）。
- **系统键盘/鼠标限制**：Windows 同样阻止用户态程序对系统标准键盘/鼠标集合直接执行原始读写，自定义通信请使用 Vendor-Defined 顶层集合（`0xFF00`）。

---

## 4. 快速调试命令

```bash
# 1. 使用内置零代码 CLI（`npx hid-handle`）
npx hid-handle list --json
npx hid-handle profiles
npx hid-handle watch --vid 0x0483
npx hid-handle probe --vid 0x0483 --pid 0x5750 --descriptor --send "01 02 03 04" --read

# 2. 或直接运行仓库示例脚本
node examples/list-devices.js
node examples/watch-devices.js
HID_VID=0x0483 HID_PID=0x5750 node examples/generic-hid.js
```
