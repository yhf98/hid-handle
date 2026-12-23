[English](CHANGELOG.md) | [简体中文](CHANGELOG.zh-CN.md)

# 更新日志

本文档记录 `hid-handle` 的所有重要版本变更。

格式遵循 [Keep a Changelog](https://keepachangelog.com/zh-CN/1.1.0/)，版本号遵循 [语义化版本（Semantic Versioning）](https://semver.org/lang/zh-CN/)。

## [1.28.0] - 2026-12-23

### 新增
- **升级内嵌 `hidapi` 并支持读取原始报告描述符**：
  - 将内嵌 `hidapi` 从 `v0.10.1` 升级至 `v0.16.0`（官方 `libusb/hidapi` 稳定版），精简非编译必需目录以保持 npm 包轻量。
  - 新增 `NativeHidDevice.getReportDescriptor()` 与 `HidDevice.getReportDescriptor()`，直接返回设备原始 HID Report Descriptor `Buffer`。
- **事件流、`AsyncIterator` 与串行 `request()`（`lib/hid-device.js`）**：
  - `HidDevice` 升级为继承 `EventEmitter`，支持 `'data'` / `'error'` / `'close'` 事件，注册 `'data'` 监听时自动启动非阻塞持续读取循环（`startReading()`、`stopReading()`、`pause()`、`resume()`、`isReading()`）。
  - 新增 `[Symbol.asyncIterator]()`，支持 `for await (const report of dev)` 消费实时报文。
  - 新增串行化 `dev.request(payload, options?)`，内置 FIFO 队列避免并发读写交错，支持自定义 `match` 匹配回调与 `timeoutMs` 超时。
- **零代码 CLI 工具（`bin/hid-handle.js`）**：
  - 新增 `"bin": { "hid-handle": "./bin/hid-handle.js" }`，提供 `list`、`profiles`、`watch`、`probe` 终端子命令（全部支持 `--json` 输出）。
- **多平台预编译二进制与严格 TypeScript CI**：
  - 将底层加载器从 `bindings` 切换为 `node-gyp-build`，引入 `prebuildify`（`npm run build:prebuild`），并在 `.github/workflows/release.yml` 中配置 macOS arm64/x64、Windows x64、Linux x64/arm64 预编译发布矩阵。
  - 新增 `package.json` `"exports"` 映射、`tsconfig.json`、`types/typecheck.ts` 与 CI 中的 `npm run typecheck`（`tsc --noEmit`）。
  - 新增 `test/streaming-and-cli.test.js`。

### 变更
- 将 `binding.gyp` 中 Linux 默认主目标（`hidhandle`）切换为 `hidraw`（`hidapi/linux/hid.c` + `-ludev`），保留 `hidhandle_libusb` 作为可选次目标。
- 同步更新 `index.d.ts` 及全套中英文双语文档（`README*`、`CHANGELOG*`、`docs/*`）。

## [1.27.0] - 2026-12-23

### 新增
- **通用多设备原生 HID 核心**（`src/generic_hid.h`、`src/generic_hid.cc`）：
  - 新增 `enumerateDevices(vendorId?, productId?)`，跨平台返回所有 USB HID 设备描述符（`path`、`vendorId`、`productId`、`serialNumber`、`releaseNumber`、`manufacturer`、`product`、`usagePage`、`usage`、`interfaceNumber`），正确兼容 Windows 2 字节 UTF-16 与 macOS/Linux 4 字节 UTF-32 `wchar_t` 解码。
  - 新增 `NativeHidDevice`（`Napi::ObjectWrap`），支持多设备并发打开（`openByPath()` 与 `open(vendorId, productId, serialNumber?)`，拒绝 `0x0000` 通配误开）、每句柄独立互斥锁、真正的 `Napi::AsyncWorker` 异步 `writeAsync`/`readAsync`、Feature Report 读写（`sendFeatureReport`/`getFeatureReport`）、`setNonBlocking()`、`getDeviceInfo()`，以及进程退出前在 `hid_exit()` 之前自动安全关闭所有句柄。
- **高阶多板端 JS/TS 封装层**（`lib/`）：
  - `lib/profiles.js`：内置 `BUILT_IN_PROFILES`（`generic`、`sabbat-hmi`、`stm32-hid`、`esp32-hid`、`rp2040-hid`、`linux-gadget-hid`）、`registerProfile()`、`getProfile()`、`listProfiles()`、`matchDeviceToProfile()`，以及支持任意报文长度（6B/8B/64B/512B）的 `toBuffer()`、`formatReport()`、`chunkPayload()`。
  - `lib/hid-device.js`：`HidDevice` 类与 `openDevice()`，支持按路径、VID/PID、Profile 及接口/UsagePage 过滤打开，提供 Profile 感知的 `writeReport`/`writeReportAsync` 与 `Symbol.dispose`。
  - `lib/device-monitor.js`：`DeviceMonitor`（继承 `EventEmitter`），支持实时触发 `'attach'` 与 `'detach'` 热插拔事件。
- **测试、示例与双语文档**：
  - 新增 `test/generic-hid.test.js`（实机 `enumerateDevices()`、非法参数防护、Profile 匹配、报文分片、Mock `HidDevice` 全生命周期、`DeviceMonitor` 监听测试）。
  - 新增 `examples/list-devices.js`、`examples/generic-hid.js`、`examples/watch-devices.js`。
  - 新增完整中英文双语文档（英文默认 + `*.zh-CN.md` 中文版：`README`、`CHANGELOG`、`CONTRIBUTING` 与 `docs/{api,board-adaptation,migration}`）。

### 变更
- 更新 `main.js` 与 `index.d.ts`，导出全部通用多板端 API，同时 100% 保留原有 21 个 Sabbat HMI 兼容导出。
- 更新 `package.json` 的 `"files"` 白名单，包含 `"lib/"`、`"README.zh-CN.md"`、`"CHANGELOG.md"`、`"CHANGELOG.zh-CN.md"` 与 `"docs/"`。

## [1.26.0] - 2026-12-23

### 新增
- 新增完整 TypeScript 类型声明 `index.d.ts` 与 MIT `LICENSE`。
- 重构 `main.js` 使用 `bindings` 加载并缓存原生插件，新增 `loadBinding()`、`getBinding()`、`initHidHandle(vid?, pid?)`，同时兼容 `HidHandle()`。
- 新增基于 Node.js 内置 `node --test` 的单元测试（`test/binding.test.js`、`test/wrapper.test.js`）与脱敏 CLI 示例（`examples/`）。
- 新增现代化 GitHub Actions 工作流：`.github/workflows/ci.yml`（`actions/checkout@v4`、`setup-node@v4`，Node 18/20/22 × Ubuntu/macOS/Windows 矩阵编译测试）及标签触发发布的 `.github/workflows/release.yml`（`--provenance`）。

### 变更
- 升级 `node-addon-api` 至 `^8.3.0`，启用 C++17 与 `NAPI_VERSION=8`，最低 Node.js 版本调整为 `>= 18.0.0`。
- 将 `hid_write_file_async_handle`、`hmi_send_wifi_info_async_handle`、`update_screen_data_async` 与 `testAsync` 重构为真正的 `Napi::AsyncWorker` 实现。
- 在 `package.json` 中添加严格 `"files"` 白名单，npm 发布包体积缩减约 99.5%（28.4 MB -> ~140 kB）。

### 修复
- **跨平台编译**：移除共享 C++ 文件中无条件引入的 Windows 头文件（`<windows.h>`、`<hidsdi.h>` 等）与 MSVC 专属 `strcpy_s`；用 `std::chrono::steady_clock` 替代 `GetTickCount64()`；修复 macOS/Linux 下 `wchar_t` 转 UTF-8 问题；修复 `binding.gyp`（`-fexceptions`、去重 Windows 源文件、补全 Linux `hidhandle_raw` 源文件、统一 `MACOSX_DEPLOYMENT_TARGET`）。
- **严重内存与死循环缺陷**：修复 `src/hidhandle.cc` 中对栈数组执行 `delete[] control_buff` 导致的崩溃及 `elem_id = 0` 覆盖错误；修复 `hmi_page_del_all_elem()` 的 UAF；修复 `slist_insert()` 空指针解引用与 `slist_contains()` 返回值反转；将 HID 断开/超时时的无限死循环改为有界重试；在 `hmi_packet.cc` 增加长度与路径穿越校验，在 `src/export.cc` 增加 JS 参数类型校验；全局 HID 句柄加 `std::mutex` 保护并注册 `napi_add_env_cleanup_hook`。
- **仓库卫生**：清理误提交的固件二进制（`.abs`）、`.hbin` 产物、IDE 配置（`.idea/`、`.vscode/`）、硬编码 Windows 路径及硬编码 Wi-Fi 密码。

### 移除
- 移除未使用的 `string-random` 运行时依赖、死代码 `setDriverType`、过时的 `.github/workflows/action.yml`（Node 14）以及不可移植的旧 `test/*.js` 脚本。

## [1.25.1] - 2023-09-08

### 变更
- 在 `src/export.cc` 中注释并禁用实验性 `StartDeviceStatusListener` / `DeviceStatusListenerThread` 导出（`4776bab`）。
- 后续清理提交（`dd3db45`..`0e408ef`，2023-09-25）移除了根目录 `product_sabbat_dual.abs`。

## [1.25.0] - 2023-09-08

### 变更
- 移除内嵌 `cJSON.c` / `cJSON.h` 并重构 `src/hmi/hmi_packet.cc` 的 JSON 序列化逻辑（`6938763`）。

## [1.24.1] - 2023-09-08

### 新增
- 新增 `update_screen_data_async` 封装（`5679a80`）及实验性设备状态监听（`579e0a1`）。

### 修复
- 修复 JSON 报文格式问题（`1fe8c2e`）及 HMI 字段顺序问题（`1186477`）。
