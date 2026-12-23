[English](README.md) | [简体中文](README.zh-CN.md)

# hid-handle

[![CI](https://github.com/yhf98/hid-handle/actions/workflows/ci.yml/badge.svg)](https://github.com/yhf98/hid-handle/actions/workflows/ci.yml)
[![Node.js](https://img.shields.io/badge/Node.js-%3E%3D18.0.0-brightgreen.svg)](https://nodejs.org/)
[![Platform](https://img.shields.io/badge/Platform-macOS%20%7C%20Windows%20%7C%20Linux-blue.svg)](#安装与编译前提)
[![TypeScript](https://img.shields.io/badge/TypeScript-Included-3178c6.svg)](index.d.ts)
[![License: MIT](https://img.shields.io/badge/License-MIT-blue.svg)](LICENSE)

**通用跨平台多板端 Node.js USB HID 原生库**（基于 `node-addon-api` v8 + `hidapi`）。

无需改写底层 C++ 代码，即可在 macOS、Windows 与 Linux 上同时枚举、打开并读写**任意 USB HID 开发板与嵌入式设备**——支持 **STM32**、**ESP32-S2/S3**、**RP2040 / Raspberry Pi Pico**、**Linux ConfigFS USB HID Gadget（MaixCAM2 / PineaCAM / 树莓派）**、自定义 Vendor HID 设备，并 100% 向下兼容 **Sabbat HMI 副屏**（`0x264a:0x232a`）全部历史接口。

---

## 核心特性

- **预编译免工具链安装（`node-gyp-build` + `prebuildify`）**：发布包支持自带 macOS（arm64/x64）、Windows（x64）、Linux（x64/arm64）预编译 N-API 二进制，无匹配时自动回退至本地 `node-gyp rebuild`。
- **多设备并发与灵活打开**：支持同时打开多个独立 HID 句柄；可按系统路径 `path`、`vendorId + productId (+ serialNumber)`、`usagePage / usage / interfaceNumber` 或板级 `profile` 精准定位复合 USB 设备接口。
- **事件流、`for await` 与串行 `request()`**：`HidDevice` 继承自 `EventEmitter`（`'data'` / `'error'` / `'close'`），支持 `for await (const report of dev)` 异步迭代，并提供内部排队串行化的 `dev.request(payload, { match, timeoutMs })` 问答协议封装。
- **新版 `hidapi` 与原始报告描述符**：Linux 默认采用 `hidraw` 后端（避免 libusb 抢占内核驱动冲突），新增 `dev.getReportDescriptor()` 直接获取设备原始 HID Report Descriptor。
- **零代码 CLI 工具（`npx hid-handle`）**：开箱提供 `list`、`profiles`、`watch`、`probe` 四个终端子命令（均支持 `--json`），无需写一行脚本即可枚举、监听和调试板端。
- **内置多板端 Profile 与报文分片**：内置 `generic`、`stm32-hid`、`esp32-hid`、`rp2040-hid`、`linux-gadget-hid`、`sabbat-hmi` 六套板级 Profile，提供 `formatReport` / `chunkPayload`（适配 6B / 8B / 64B / 512B 任意报文长度），并支持 `registerProfile()` 运行时扩展。
- **严格 TypeScript 类型 & 100% 向下兼容**：[`index.d.ts`](index.d.ts) 通过严格 `tsc --noEmit` 校验；原 `HidHandle()`、`initHidHandle()` 及全部 21 个 Sabbat HMI 导出函数与固件线协议完全保留。

---

## 系统架构

```mermaid
flowchart TB
    App["JS / TS 应用层"]
    High["通用封装层<br/>HidDevice · BoardProfile · DeviceMonitor · formatReport / chunkPayload"]
    Native["Node.js N-API 原生层 (node-addon-api v8)<br/>NativeHidDevice · enumerateDevices · 21 个兼容 HMI 接口"]
    HidApi["hidapi 跨平台适配层"]
    OS["macOS (IOKit) · Windows (HID API) · Linux (hidraw / libusb)"]

    App --> High --> Native --> HidApi --> OS
```

---

## 安装与编译前提

- **Node.js**：`>= 18.0.0`（已在 Node 18 / 20 / 22 上验证）
- **macOS（Apple Silicon & Intel）**：安装 Xcode Command Line Tools：
  ```bash
  xcode-select --install
  ```
- **Ubuntu / Debian Linux**：安装编译工具链与 HID 开发库：
  ```bash
  sudo apt-get update
  sudo apt-get install -y build-essential python3 pkg-config libudev-dev libusb-1.0-0-dev
  ```
- **Windows**：安装 Visual Studio Build Tools（勾选 **Desktop development with C++**）与 Python 3。

### 安装依赖

存在预编译包时 `node-gyp-build` 会自动加载对应平台的 N-API 二进制（无需本地 C++ 编译器）；无预编译包时自动回退至源码编译：

```bash
npm install hid-handle
```

### 零代码 CLI 调试（`npx hid-handle`）

```bash
npx hid-handle list                         # 列出所有已连接的 USB HID 开发板
npx hid-handle profiles                     # 查看内置板级 Profile
npx hid-handle watch --vid 0x0483           # 实时监听 USB HID 插拔事件
npx hid-handle probe --vid 0x0483 --pid 0x5750 --descriptor --send "01 02" --read
```

### 从源码编译与测试

```bash
npm install --ignore-scripts
npm run build
npm run typecheck
npm test
```

---

## 快速开始

### 1. 枚举已连接的 USB HID 设备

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

// 按板级 Profile 或接口属性过滤
const stm32List = enumerateDevices({ profile: 'stm32-hid', usagePage: 0xff00 });
```

### 2. 打开任意开发板并读写 HID 报文

```js
const { openDevice, chunkPayload } = require('hid-handle');

// 支持按 path、VID/PID(+serialNumber)、profile 或过滤对象打开
const dev = openDevice({ vendorId: 0x0483, productId: 0x5750 });

async function main() {
  try {
    console.log('已连接设备:', dev.getInfo(), '匹配 Profile:', dev.profile.id);

    // 按当前 Profile 自动加 reportId 并补齐至 reportSize（默认 64B）
    const written = await dev.writeReportAsync(Buffer.from([0x01, 0x02, 0x03]));
    console.log('已写入字节:', written);

    // 任意长度载荷按 8B / 64B 自动分片发送
    for (const frame of chunkPayload('PING-MCU', { reportId: 0, reportSize: 8, pad: true })) {
      await dev.writeAsync(frame);
    }

    // 异步读取（超时返回空 Buffer，不会阻塞主线程）
    const reply = await dev.readAsync(dev.profile.reportSize, 1000);
    console.log('收到回复:', reply.toString('hex'));

    // 串行化请求-应答（支持回包匹配函数）与原始报告描述符读取
    const ack = await dev.request([0x01, 0x02], {
      timeoutMs: 1000,
      match: (buf) => buf[0] === 0xaa,
    });
    console.log('ACK:', ack.toString('hex'), '描述符长度:', dev.getReportDescriptor().length);

    // 也可通过 `for await` 或 `dev.on('data', ...)` 持续接收数据流
    for await (const report of dev) {
      console.log('数据流报文:', report.toString('hex'));
      break;
    }
  } finally {
    dev.close();
  }
}

main();
```

### 3. 注册自定义开发板 Profile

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

### 4. 热插拔监听（`DeviceMonitor`）

```js
const { DeviceMonitor, matchDeviceToProfile } = require('hid-handle');

const monitor = new DeviceMonitor({
  filter: { vendorId: 0x0483 },
  intervalMs: 500,
  unref: false,
});

monitor.on('attach', (dev) => {
  console.log('[接入]', dev.product, matchDeviceToProfile(dev).id, dev.path);
});

monitor.on('detach', (dev) => {
  console.log('[拔出]', dev.product, dev.path);
});

monitor.start();
```

### 5. TypeScript 使用示例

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

### 6. 兼容旧版 Sabbat HMI 副屏用法

```js
const { HidHandle, initHidHandle } = require('hid-handle');

async function runLegacyHmi() {
  const state = initHidHandle(); // 默认 0x264a:0x232a，也可传入自定义 (vid, pid)
  console.log('HID 状态:', state);

  const hid = await HidHandle();
  console.log('设备信息:', hid.get_device_info());
  await hid.hmi_send_wifi_info_async_handle('MySSID', 'MyPassword');
}

runLegacyHmi();
```

---

## 文档与示例导航

| 文档 / 目录 | 说明 |
| --- | --- |
| [`docs/api.zh-CN.md`](docs/api.zh-CN.md) | 完整 API 参考（通用多板端 API、Profile、分片、热插拔与兼容 HMI 接口） |
| [`docs/board-adaptation.zh-CN.md`](docs/board-adaptation.zh-CN.md) | 多板端适配与排错指南（STM32 / ESP32 / RP2040 / Linux USB Gadget / Linux udev / macOS / Windows） |
| [`docs/migration.zh-CN.md`](docs/migration.zh-CN.md) | 从 `v1.25.x` 升级至 `v1.27.0` 迁移指南 |
| [`examples/`](examples/) | 可直接运行的命令行示例（[`list-devices.js`](examples/list-devices.js)、[`generic-hid.js`](examples/generic-hid.js)、[`watch-devices.js`](examples/watch-devices.js)、[`device-info.js`](examples/device-info.js)、[`send-wifi.js`](examples/send-wifi.js)、[`update-screen.js`](examples/update-screen.js)、[`generate-ui.js`](examples/generate-ui.js)） |
| [`CHANGELOG.zh-CN.md`](CHANGELOG.zh-CN.md) | 版本变更记录 |
| [`CONTRIBUTING.zh-CN.md`](CONTRIBUTING.zh-CN.md) | 本地开发构建、测试与新增开发板 Profile 贡献指南 |
| [`LICENSE`](LICENSE) | MIT 开源许可证 |

---

## 许可证

[MIT](LICENSE) © 2023–2026 Yao hengfeng
