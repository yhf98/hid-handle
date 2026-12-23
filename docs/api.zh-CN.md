# API 参考手册 (API Reference)

[English](api.md) | **简体中文**

> 对应版本：`hid-handle v1.27.0`（Node.js `>= 18.0.0`，N-API v8，完整 TypeScript 定义见 [`index.d.ts`](../index.d.ts)）。
>
> 相关文档：[README](../README.zh-CN.md) | [多板端适配指南](./board-adaptation.zh-CN.md) | [升级迁移指南](./migration.zh-CN.md)

---

## 目录

1. [设备发现与打开](#1-设备发现与打开)
2. [`HidDevice` 类](#2-hiddevice-类)
3. [板端 Profile 与报告封包工具](#3-板端-profile-与报告封包工具)
4. [`DeviceMonitor` 热插拔监听](#4-devicemonitor-热插拔监听)
5. [底层原生绑定 (`NativeHidDevice` / `loadBinding`)](#5-底层原生绑定-nativehiddevice--loadbinding)
6. [旧版 Sabbat HMI 兼容 API](#6-旧版-sabbat-hmi-兼容-api)
7. [核心 TypeScript 类型定义](#7-核心-typescript-类型定义)

---

## 1. 设备发现与打开

### `enumerateDevices(filterOrVid?, pid?)`

枚举当前系统所有已连接的 USB HID 设备（跨 macOS IOKit / Windows HID / Linux libusb & hidraw）。

```ts
function enumerateDevices(): EnumeratedHidDevice[];
function enumerateDevices(vendorId: number, productId?: number): EnumeratedHidDevice[];
function enumerateDevices(filter: DeviceFilter): EnumeratedHidDevice[];
```

- **无参数**或传 `null`/`undefined`：返回全部已连接 HID 设备（底层调用 `hid_enumerate(0, 0)`）。
- **传数字 `(vendorId, productId?)`**：按 VID（及可选 PID，`0` 表示不过滤该项）枚举。
- **传过滤对象 `DeviceFilter`**：支持按 `path`、`vendorId`、`productId`、`serialNumber`、`usagePage`、`usage`、`interfaceNumber`、`manufacturer`（子串或 `RegExp`）、`product`（子串或 `RegExp`）、`profile`（Profile ID 字符串或 `BoardProfile` 对象）组合过滤。
- **异常**：参数既非数字也非对象时抛出 `TypeError`；VID/PID 超出 `0x0000..0xFFFF` 时抛出 `RangeError`。

```js
const { enumerateDevices } = require('hid-handle');

const all = enumerateDevices();
const stm32 = enumerateDevices({ profile: 'stm32-hid' });
const vendorIf = enumerateDevices({ vendorId: 0x0483, usagePage: 0xff00 });
```

### `findDevices(filter?)`

`enumerateDevices(filter || undefined)` 的语义化别名。

```ts
function findDevices(filter?: DeviceFilter): EnumeratedHidDevice[];
```

### `openDevice(options)`

`HidDevice.open(options, { binding: loadBinding() })` 的便捷入口，支持按路径、VID/PID（+ 序列号）、板端 Profile 或复合条件打开任意 USB HID 设备。

```ts
function openDevice(options: string | OpenDeviceOptions): HidDevice;
```

```js
const { openDevice } = require('hid-handle');

const dev1 = openDevice({ vendorId: 0x0483, productId: 0x5750 });
const dev2 = openDevice({ profile: 'esp32-hid', interfaceNumber: 1 });
const dev3 = openDevice('/dev/hidraw0'); // 直接传 OS 设备路径
```

---

## 2. `HidDevice` 类

高层多设备 USB HID 句柄封装（继承自 `EventEmitter`），内置板端 `profile` 自动匹配、报告封包、事件流持续读取、`for await` 异步迭代、串行请求-应答与原始报告描述符读取能力；每个实例持有独立原生句柄，支持同时打开多块开发板。

### 构造函数

```ts
new HidDevice(
  nativeHandle: NativeHidDevice,
  meta?: Partial<EnumeratedHidDevice>,
  profile?: BoardProfile | null
)
```

- `nativeHandle`：底层 `NativeHidDevice` 实例（或单元测试中的 Mock 句柄）。
- `meta`：枚举元数据（`path`、`vendorId`、`productId`、`interfaceNumber` 等），挂载为实例属性 `device.meta`。
- `profile`：显式指定板端配置；省略或传 `null` 时自动调用 `matchDeviceToProfile(meta)`，挂载为实例属性 `device.profile`。

### 静态方法 `HidDevice.open(options, context?)`

```ts
static open(
  options: string | OpenDeviceOptions,
  context?: { binding?: HidHandleBinding }
): HidDevice
```

**打开策略优先级**：
1. **`options` 为字符串或含非空 `options.path`**：直接调用 `NativeHidDevice.openByPath(path)`。
2. **包含 `usagePage` / `usage` / `interfaceNumber` / `manufacturer` / `product`，或仅指定 `vendorId` / `profile`（未给出完整 VID+PID）**：先调用 `enumerateDevices` 过滤，找到首个匹配设备后按其 `path` 调用 `openByPath`；未找到时抛出 `Error`。
3. **给出显式 `vendorId` + `productId`（+ 可选 `serialNumber`）**：优先枚举解析精确 `path` 打开（可填充完整 `meta`），若未命中则回退调用 `NativeHidDevice.open(vendorId, productId, serialNumber?)`。
4. 缺少有效条件时抛出 `TypeError`；底层打开失败（如设备不存在、权限不足或被系统独占）抛出 `Error`。

### 实例属性与方法

| 成员 | 签名 | 默认值与行为说明 |
| --- | --- | --- |
| `meta` | `Partial<EnumeratedHidDevice>` | 设备描述信息副本（`path`、`vendorId`、`productId` 等） |
| `profile` | `BoardProfile` | 生效的板端 Profile，用于 `writeReport` / `writeReportAsync` 默认封包参数 |
| `isOpen()` | `() => boolean` | 查询底层 HID 句柄是否处于打开状态 |
| `close()` | `() => void` | 关闭底层 HID 句柄，**幂等**（重复调用安全） |
| `getInfo()` | `() => NativeDeviceStrings` | 读取实时设备字符串 `{ manufacturer, product, serialNumber }`；设备已关闭时抛出 `Error` |
| `getReportDescriptor()` | `() => Buffer` | 读取设备原始 HID Report Descriptor 字节（最高 4096B）；设备已关闭或底层不支持时抛出 `Error` |
| `write(data)` | `(data: ReportInput) => number` | 通过 `toBuffer(data)` 转换后同步发送原始 HID 报告，返回写入字节数；数据为空抛出 `RangeError`，设备已关闭或写入失败抛出 `Error` |
| `writeAsync(data)` | `(data: ReportInput) => Promise<number>` | 在 libuv 线程池（`Napi::AsyncWorker`）中异步写入原始报告，不阻塞事件循环，返回写入字节数 `Promise` |
| `writeReport(payload, opts?)` | `(payload: ReportInput, opts?: ReportFormatOptions) => number` | 使用 `formatReport(payload, ...)` 按 `device.profile`（可由 `opts` 覆盖 `reportId`/`reportSize`/`pad`）封包后同步写入 |
| `writeReportAsync(payload, opts?)` | `(payload: ReportInput, opts?: ReportFormatOptions) => Promise<number>` | 同 `writeReport`，异步执行并返回 `Promise<number>` |
| `read(maxLength?, timeoutMs?)` | `(maxLength = 64, timeoutMs = 1000) => Buffer` | 同步带超时读取输入报告（`maxLength` 自动钳位到 `1..65536`）。**超时无数据时返回空 `Buffer`（长度 `0`）**；设备断开或已关闭时抛出 `Error` |
| `readAsync(maxLength?, timeoutMs?)` | `(maxLength = 64, timeoutMs = 1000) => Promise<Buffer>` | 在 libuv 线程池中异步读取输入报告；超时 resolve 为空 `Buffer`，断开/错误 reject `Error` |
| `sendFeatureReport(data)` | `(data: ReportInput) => number` | 发送 HID Feature Report（首字节为 Report ID），返回写入字节数 |
| `getFeatureReport(reportId, length?)` | `(reportId: number, length = 64) => Buffer` | 读取指定 `reportId`（`0..255`）的 Feature Report，返回实际读取的 `Buffer` |
| `setNonBlocking(enabled)` | `(enabled: boolean) => void` | 设置底层 HID 句柄是否非阻塞模式（`hid_set_nonblocking`） |
| `startReading(opts?)` | `(opts?: ReadLoopOptions) => this` | 启动后台非阻塞 `readAsync` 循环（默认 `{ maxLength: 64, timeoutMs: 100 }`，幂等；注册首个 `'data'` 监听器时自动启动） |
| `stopReading()` | `() => this` | 停止后台持续读取循环 |
| `pause()` / `resume()` | `() => this` | 暂停或恢复持续读取 |
| `isReading()` | `() => boolean` | 查询持续读取循环是否运行中 |
| `request(payload, opts?)` | `(payload: ReportInput, opts?: RequestOptions) => Promise<Buffer>` | 串行化 FIFO 写后读问答（`{ timeoutMs, maxLength, match, reportId, reportSize, pad, raw }`），与持续读取循环自动协同不冲突 |
| `[Symbol.asyncIterator]()` | `() => AsyncIterableIterator<Buffer>` | 支持 `for await (const report of dev)` 消费报文流；`break`、`return` 或 `close()` 时自动清理监听器 |
| `[Symbol.dispose]()` | `() => void` | 若运行环境支持 `Symbol.dispose`，调用 `this.close()`（支持 `using dev = openDevice(...)`） |

### `HidDevice` 事件

| 事件名 | 回调签名 | 触发时机 |
| --- | --- | --- |
| `'data'` | `(report: Buffer) => void` | 每次收到非空 HID 输入报告时触发（设备打开且未暂停时注册监听器会自动启动读取） |
| `'error'` | `(err: Error) => void` | 后台持续读取遇到 I/O 异常或断开时触发 |
| `'close'` | `() => void` | 调用 `close()` 关闭句柄时触发一次 |

---

## 3. 板端 Profile 与报告封包工具

### `BUILT_IN_PROFILES`

只读内置板端配置表（模块初始化时自动注册到 Profile 注册表）：

| Profile ID | 名称 (`name`) | `vendorId` | `productId` | `reportSize` | `reportId` | `padReports` |
| --- | --- | --- | --- | --- | --- | --- |
| `generic` | Generic USB HID Device | — | — | `64` | `0` | `true` |
| `sabbat-hmi` | Sabbat HMI Companion Display | `0x264a` | `0x232a` | `64` | `0` | `true` |
| `stm32-hid` | STM32 Custom HID | `0x0483` | — | `64` | `0` | `true` |
| `esp32-hid` | ESP32-S2/S3 USB HID | `0x303a` | — | `64` | `0` | `true` |
| `rp2040-hid` | Raspberry Pi Pico / RP2040 HID | `0x2e8a` | — | `64` | `0` | `true` |
| `linux-gadget-hid` | Linux ConfigFS USB HID Gadget (MaixCAM2/PineaCAM/RPi) | — | — | `64` | `0` | `false` |

### Profile 管理函数

- **`registerProfile(profile)`**
  - 签名：`(profile: Partial<BoardProfile> & { id: string }) => BoardProfile`
  - 注册或更新自定义板端 Profile。默认补齐 `reportSize = 64`、`reportId = 0`、`padReports = true`、`name = id`。`id` 非非空字符串抛出 `TypeError`，`reportSize < 1` 抛出 `RangeError`。
- **`getProfile(id)`**
  - 签名：`(id: string) => BoardProfile | null`
  - 按 ID 返回已注册 Profile 副本，不存在返回 `null`。
- **`listProfiles()`**
  - 签名：`() => BoardProfile[]`
  - 返回当前注册表中所有板端 Profile 副本数组。
- **`matchDeviceToProfile(deviceInfo)`**
  - 签名：`(deviceInfo: Partial<EnumeratedHidDevice>) => BoardProfile`
  - 按权重评分匹配：`productId` (+20) > `vendorId` (+10) > `usagePage` (+5) = `usage` (+5) > `interfaceNumber` (+3)；若无精确字段命中，再检查 `manufacturer`/`product` 是否包含 `linux`/`gadget`/`configfs`/`maixcam`/`pineacam`/`sipeed` 以匹配 `linux-gadget-hid`；最终回退到 `generic`。

### 二进制转换与报告分片函数

- **`toBuffer(data)`**
  - 签名：`(data: Buffer | Uint8Array | number[] | string) => Buffer`
  - 将 `Buffer`、`Uint8Array`、`0..255` 整数数组或 UTF-8 字符串统一转为 `Buffer`。类型非法或数组元素越界时抛出 `TypeError`。
- **`formatReport(payload, options?)`**
  - 签名：`(payload: BinaryInput, options?: { reportId?: number | null | false; reportSize?: number; pad?: boolean }) => Buffer`
  - 默认值：`reportId = 0`、`reportSize = 64`、`pad = true`。
  - 当 `reportId` 为 `0..255` 整数时，在头部前置 1 字节 Report ID；传 `null` 或 `false` 时不前置 Report ID。
  - 当 `pad = true` 时，数据区用 `0x00` 补齐至 `reportSize`（总长度为 `reportSize + 1` 或 `reportSize`）；当 `payload` 长度超过 `reportSize` 时抛出 `RangeError`。
- **`chunkPayload(payload, options?)`**
  - 签名：`(payload: BinaryInput, options?: ReportFormatOptions) => Buffer[]`
  - 将任意长度数据按 `reportSize` 切分为多帧报告数组，支持任意板端包长（如 `6`、`8`、`64`、`512` 字节）。空数据仍返回 1 帧空报告。

```js
const { chunkPayload } = require('hid-handle');

// 将 20 字节数据按 8 字节报告切分为 3 帧（前置 reportId=0x00 并零填充）
const frames = chunkPayload(Buffer.alloc(20, 0xab), {
  reportId: 0x00,
  reportSize: 8,
  pad: true,
});
// frames.length === 3，每帧长度 9 字节（1B reportId + 8B payload）
```

---

## 4. `DeviceMonitor` 热插拔监听

继承自 `node:events` 的 `EventEmitter`，通过定时差分 `enumerateDevices` 监听 USB HID 设备插拔。

### 构造函数

```ts
new DeviceMonitor(options?: {
  filter?: DeviceFilter | null;      // 默认 null（监听所有 HID 设备）
  intervalMs?: number;               // 轮询间隔毫秒，默认 1000，最小 20（小于 20 抛出 RangeError）
  enumerateFn?: () => EnumeratedHidDevice[]; // 可注入自定义枚举函数（便于单元测试）
  unref?: boolean;                   // 默认 true（调用 timer.unref()，不阻止 Node 进程退出）
  emitInitial?: boolean;             // 默认 false（首次 start() 时是否对已插设备触发 attach）
})
```

### 方法

| 方法 | 签名 | 说明 |
| --- | --- | --- |
| `start()` | `() => this` | 启动轮询（幂等；先同步执行一次 `pollNow(emitInitial)` 建立基线） |
| `stop()` | `() => this` | 停止轮询定时器（幂等） |
| `isRunning()` | `() => boolean` | 当前是否处于监听中 |
| `pollNow(emitEvents?)` | `(emitEvents = true) => EnumeratedHidDevice[]` | 手动触发一次枚举与差分，返回当前匹配的在线设备列表 |
| `getConnectedDevices()` | `() => EnumeratedHidDevice[]` | 返回最近一次扫描记录的在线设备列表 |

### 事件

| 事件名 | 回调签名 | 触发时机 |
| --- | --- | --- |
| `'attach'` | `(device: EnumeratedHidDevice) => void` | 检测到新 `device.path` 接入（或在 `emitInitial: true` 时初始化触发） |
| `'detach'` | `(device: EnumeratedHidDevice) => void` | 之前在线的 `device.path` 消失 |
| `'error'` | `(err: Error) => void` | 枚举过程发生异常且存在 `'error'` 监听器时触发 |

---

## 5. 底层原生绑定 (`NativeHidDevice` / `loadBinding`)

### 加载函数

- **`loadBinding()`** / **`getBinding()`**：同步加载并缓存原生模块 `hidhandle.node`（通过 `node-gyp-build(__dirname)` 自动解析 `prebuilds/`、`build/Release/`、`build/Debug/` 路径）。若尚未编译，抛出带 `npm run build` 提示及 `.cause` 的 `Error`。

### `NativeHidDevice`（C++ `Napi::ObjectWrap`）

通过 `loadBinding().NativeHidDevice` 访问，禁止直接 `new NativeHidDevice()`（会抛出 `TypeError`）：

- **静态工厂**：
  - `NativeHidDevice.openByPath(path: string): NativeHidDevice` — 非空字符串校验，打开失败时抛出带 `hid_error(NULL)` 信息的 `Error`。
  - `NativeHidDevice.open(vendorId: number, productId: number, serialNumber?: string): NativeHidDevice` — 严格校验 `0x0001..0xFFFF`（**禁止 `0x0000` 通配符打开随机系统设备**），自动将可选 UTF-8 `serialNumber` 转为平台宽字符（Windows UTF-16 / macOS & Linux UTF-32）。
- **实例方法**（全部受每句柄独立 `std::mutex` 保护，且在 Node 环境退出钩子中自动关闭后才调用 `hid_exit()`）：
  - `isOpen(): boolean`
  - `close(): void`
  - `write(data: Buffer | Uint8Array): number`
  - `writeAsync(data: Buffer | Uint8Array): Promise<number>`
  - `read(maxLength?: number, timeoutMs?: number): Buffer`（默认 `64`, `1000`；超时返回空 `Buffer`）
  - `readAsync(maxLength?: number, timeoutMs?: number): Promise<Buffer>`
  - `sendFeatureReport(data: Buffer | Uint8Array): number`
  - `getFeatureReport(reportId: number, length?: number): Buffer`（默认 `64`）
  - `setNonBlocking(nonblock: boolean): void`
  - `getDeviceInfo(): { manufacturer: string; product: string; serialNumber: string }`
  - `getReportDescriptor(): Buffer`

---

## 5.5 零代码 CLI 工具（`npx hid-handle`）

通过 `"bin": { "hid-handle": "./bin/hid-handle.js" }` 自动提供终端命令（所有子命令均支持 `--json`）：

| 命令 | 说明 |
| --- | --- |
| `hid-handle list [--vid 0x..] [--pid 0x..] [--profile <id>] [--json]` | 枚举所有已连接 USB HID 开发板，展示 VID:PID、接口号、UsagePage、匹配 Profile 与系统路径 |
| `hid-handle profiles [--json]` | 列出所有内置板端 Profile（`BUILT_IN_PROFILES`） |
| `hid-handle watch [--vid 0x..] [--pid 0x..] [--profile <id>] [--interval 500] [--json]` | 实时输出 `[ATTACH]` / `[DETACH]` 热插拔事件直至 Ctrl+C |
| `hid-handle probe (<path> \| --vid 0x.. --pid 0x.. [--serial <sn>]) [--profile <id>] [--descriptor] [--send "01 02"] [--read] [--raw] [--timeout 1000] [--report-size 64] [--json]` | 打开指定设备，查看设备字符串、可选十六进制转储 `getReportDescriptor()` 及可选读写测试 |
| `hid-handle --version` / `--help` | 查看版本号或帮助信息 |

---

## 6. 旧版 Sabbat HMI 兼容 API

面向原 Sabbat HMI 桌面副屏（默认 `VID=0x264a, PID=0x232a`）的 20 个导出接口与顶层包装函数均 **100% 向后兼容**（线协议字节序保持不变）。

### 顶层辅助函数

- **`HidHandle(): Promise<HidHandleBinding>`**：兼容旧版异步入口，返回解析为缓存原生绑定对象的 `Promise`。
- **`initHidHandle(vid?, pid?): number`**：探测或切换旧版 HMI 全局 VID/PID（默认 `0x264a, 0x232a`），返回 `0`（成功）或负错误码（`0x0000` 通配符返回 `-1`）。

### 旧版原生导出速查表（`HidHandleBinding`）

| 导出函数 | 签名 | 说明 |
| --- | --- | --- |
| `hid_init_handle` / `initHidHandle` | `(vid?: number, pid?: number) => number` | 探测/设置旧版 HMI 设备 VID/PID，返回 `0` 或 `-1` |
| `get_device_info` | `() => DeviceInfo` | 读取 `{ manufact, product, serial_num, indexed }`（已修复跨平台 UTF-8 转换） |
| `hid_write_file_handle` | `(localFilePath, remoteFileName, fileType) => number` | 同步分片传输本地文件到 HMI |
| `hid_write_file_async_handle` | `(localFilePath, remoteFileName, fileType) => Promise<number>` | 异步（`AsyncWorker`）传输本地文件 |
| `hid_write_buff_handle` | `(buffer: string \| Buffer, length, fileType) => number` | 同步发送缓冲区（长度已安全钳位至实际大小） |
| `hid_io_control_handle` | `(cmd, target, data, dataLen) => number` | 发送 HMI IO 控制指令（含 ACK 超时重试上限） |
| `hmi_send_wifi_info_handle` | `(wifiName, wifiPassword) => number` | 同步下发 Wi-Fi 配置 |
| `hmi_send_wifi_info_async_handle` | `(wifiName, wifiPassword) => Promise<number>` | 异步（`AsyncWorker`）下发 Wi-Fi 配置 |
| `generate_ui_handle` | `(elements: ObjAttr[], pkgPath, wifiName, wifiPwd) => number` | 打包 UI 元素与资源生成 `hmi_res.hbin` |
| `hmi_unpacket_file_handle` | `(filepath, outPath) => number` | 解包 `hmi_res.hbin` 到输出目录（已防路径穿越） |
| `hmi_update_screen_data` | `(elemId, data, dataLen?) => number` | 更新单个屏幕元素文本 |
| `hmi_batch_update_screen_data` | `(elements: ObjAttr[]) => number` | 同步批量更新屏幕元素数据与变量 |
| `update_screen_data_async` | `(elements: ObjAttr[]) => Promise<number>` | 异步（`AsyncWorker`）批量更新屏幕元素 |
| `hmi_page_update_elem_var_handle` | `() => number` | 示例：更新内存/CPU/网络/磁盘元素变量 |
| `hmi_update_obj_var_handle` | `() => number` | 示例：更新默认变量元素 |
| `format_device_handle` | `() => number` | 发送清空设备文件指令 |
| `hmi_create_obj_test_handle` | `() => number` | 内部测试：创建示例标签对象 |
| `test_fresh_handle` | `() => number` | 内部测试：进度图打包测试（占位参数） |
| `test_handle` | `() => number` | 同步连通性测试，返回 `0` |
| `testAsync` | `() => Promise<string>` | 异步 `AsyncWorker` 测试，resolve `"Async operation completed"` |

---

## 7. 核心 TypeScript 类型定义

完整声明位于 [`index.d.ts`](../index.d.ts)，主要接口摘要：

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
