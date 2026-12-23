[English](CONTRIBUTING.md) | [简体中文](CONTRIBUTING.zh-CN.md)

# 贡献指南（Contributing）

欢迎向 `hid-handle` 贡献代码、文档与开发板 Profile！本指南介绍在 macOS、Linux、Windows 下本地构建、运行测试以及新增 USB HID 开发板 Profile 的完整流程。

---

## 1. 本地开发环境准备

### 前置依赖
- **Node.js `>= 18.0.0`** 与 **Python 3**（`node-gyp` 构建必需）
- **macOS**：安装 Xcode Command Line Tools（`xcode-select --install`）
- **Linux（Ubuntu / Debian）**：
  ```bash
  sudo apt-get update
  sudo apt-get install -y build-essential python3 pkg-config libudev-dev libusb-1.0-0-dev
  ```
- **Windows**：安装 Visual Studio Build Tools，并勾选 **Desktop development with C++** 工作负载。

### 克隆、编译与测试

```bash
git clone https://github.com/yhf98/hid-handle.git
cd hid-handle

npm install --ignore-scripts
npm run build
npm test
```

提交 Pull Request 前，请同时检查发布包内容与实时枚举脚本：

```bash
npm pack --dry-run
node examples/list-devices.js
```

---

## 2. 目录结构说明

- `src/generic_hid.{h,cc}` — 通用多板端 N-API `enumerateDevices` 与 `NativeHidDevice`（`Napi::ObjectWrap` + `AsyncWorker`）。
- `src/export.cc`、`src/hidhandle.{h,cc}`、`src/hmi/*` — N-API 导出注册及旧版 Sabbat HMI 协议层（**请勿破坏硬件固件线协议字节布局**）。
- `lib/profiles.js` — 内置 `BoardProfile` 注册表、设备匹配器及 `formatReport` / `chunkPayload` 报文工具。
- `lib/hid-device.js` — 高阶 `HidDevice` 封装与设备过滤匹配。
- `lib/device-monitor.js` — 热插拔监听器 `DeviceMonitor`（继承 `EventEmitter`）。
- `main.js` 与 `index.d.ts` — 公共 CommonJS 入口与 TypeScript 类型声明。
- `test/` — 无需实体硬件即可运行的 `node --test` 单元测试套件。
- `examples/` — 命令行演示脚本（请通过命令行参数或环境变量传参，严禁硬编码密码或个人路径）。

---

## 3. 新增开发板 `BoardProfile` 指南

如需为新的 USB HID 开发板（如 MCU 开发板或嵌入式 Linux USB Gadget）增加官方 Profile：

1. 将开发板接入电脑并查看其 USB HID 描述符：
   ```bash
   node examples/list-devices.js
   ```
   记录 `vendorId`、`productId`（若匹配整个厂商系列可省略）、`usagePage`、`usage`、`interfaceNumber`，以及固件约定的报文长度（`reportSize`）与 Report ID（`reportId`）。
2. 在 [`lib/profiles.js`](lib/profiles.js) 的 `BUILT_IN_PROFILES` 中添加配置：
   ```js
   'my-board-hid': Object.freeze({
     id: 'my-board-hid',
     name: 'My Board USB HID',
     vendorId: 0x1209,
     productId: 0x0001, // 如匹配整个厂商 VID 系列可省略
     reportSize: 64,
     reportId: 0,
     padReports: true,
   }),
   ```
3. 在 [`test/generic-hid.test.js`](test/generic-hid.test.js) 中补充 `getProfile()` 与 `matchDeviceToProfile()` 单元测试。
4. 在 [`docs/board-adaptation.zh-CN.md`](docs/board-adaptation.zh-CN.md)（及对应英文版 [`docs/board-adaptation.md`](docs/board-adaptation.md)）补充该板端的固件描述符、`udev` 规则或报文长度说明。

---

## 4. Pull Request 检查清单

- [ ] `npm run build` 编译 **0 错误、0 警告**。
- [ ] `npm test`（`node --test`）在无实体 HID 硬件环境下 100% 通过。
- [ ] 凡在 `main.js` 或 `src/export.cc` 中新增/修改的导出均已同步至 [`index.d.ts`](index.d.ts) 与 [`docs/api.zh-CN.md`](docs/api.zh-CN.md) / [`docs/api.md`](docs/api.md)。
- [ ] 原 Sabbat HMI 兼容导出与固件通信字节布局保持 100% 向后兼容。
- [ ] `npm pack --dry-run` 仅包含预期发布文件（无固件二进制、字体、IDE 配置或本地产物）。
- [ ] 代码、测试、示例与文档中无任何硬编码 Wi-Fi 密码、Token 或本机绝对路径。
- [ ] 如涉及面向用户的特性或修复，已同步更新 [`CHANGELOG.zh-CN.md`](CHANGELOG.zh-CN.md) 与 [`CHANGELOG.md`](CHANGELOG.md)。
