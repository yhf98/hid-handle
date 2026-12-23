# 升级与迁移指南 (`v1.25.x` -> `v1.27.0`)

[English](migration.md) | **简体中文**

> 本文档帮助从旧版 `hid-handle`（`v1.25.x` 及更早版本）平滑升级到 `v1.27.0` 通用多板端版本。
>
> 相关文档：[README](../README.zh-CN.md) | [API 参考手册](./api.zh-CN.md) | [多板端适配指南](./board-adaptation.zh-CN.md)

---

## 1. 向后兼容性保证

升级到 `v1.27.0` 时，**现有基于旧版 Sabbat HMI 的业务代码无需立即修改即可继续运行**：

- `const { HidHandle } = require('hid-handle'); const api = await HidHandle();` 完全保留。
- 原有的全部 **20 个** N-API 导出函数名称与参数顺序保持不变（`hid_init_handle`、`get_device_info`、`hid_write_file_handle`、`hid_write_file_async_handle`、`hid_write_buff_handle`、`hid_io_control_handle`、`hmi_send_wifi_info_handle`、`hmi_send_wifi_info_async_handle`、`generate_ui_handle`、`hmi_page_update_elem_var_handle`、`hmi_unpacket_file_handle`、`hmi_update_obj_var_handle`、`hmi_update_screen_data`、`hmi_batch_update_screen_data`、`update_screen_data_async`、`hmi_create_obj_test_handle`、`test_handle`、`testAsync`、`format_device_handle`、`test_fresh_handle`）。
- 嵌入式 HMI 固件的二进制 `.hbin` 结构体布局（`obj_attr_t`、`#pragma pack(push, 4)`）与控制命令线协议字节序**严格保持兼容**。

---

## 2. 推荐迁移路径：从 `await HidHandle()` 到 `openDevice()` / `HidDevice`

### 旧版写法（`v1.25.x`，仅限单一全局句柄与固定 VID/PID）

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

### 新版写法（`v1.27.0`）

1. **如果你仍需调用 Sabbat HMI 专属协议**（如 UI 打包、屏幕批量刷新），可继续使用 `loadBinding()`（同步，无需无意义 `await`）或 `initHidHandle(vid?, pid?)`：
   ```js
   const { loadBinding, initHidHandle } = require('hid-handle');

   if (initHidHandle(0x264a, 0x232a) === 0) {
     const hmi = loadBinding();
     await hmi.update_screen_data_async([{ obj_id: 1, obj_type: 1, obj_data: '42%' }]);
   }
   ```
2. **如果你要接入任意 USB HID 开发板（STM32 / ESP32 / RP2040 / Linux Gadget / 自定义板端）或多板并发**：推荐迁移到通用高层 API `enumerateDevices` + `openDevice` + `HidDevice` + `DeviceMonitor`：
   ```js
   const { enumerateDevices, openDevice, DeviceMonitor } = require('hid-handle');

   // 1) 枚举任意板端
   const devices = enumerateDevices({ profile: 'stm32-hid' });
   console.log(devices);

   // 2) 打开独立句柄（支持多块板子同时打开）
   const dev = openDevice({ vendorId: 0x0483, productId: 0x5750 });
   try {
     await dev.writeReportAsync([0x01, 0x02, 0x03]);
     const data = await dev.readAsync(64, 1000);
     console.log('Received:', data);
   } finally {
     dev.close();
   }

   // 3) 监听热插拔
   const monitor = new DeviceMonitor({ filter: { vendorId: 0x0483 }, intervalMs: 1000 });
   monitor.on('attach', (d) => console.log('Attached:', d.path));
   monitor.on('detach', (d) => console.log('Detached:', d.path));
   monitor.start();
   ```

---

## 3. 重要行为变化与安全改进

升级时请注意以下显著行为修复与变更：

| 变更项 | `v1.25.x` 旧行为 | `v1.27.0` 新行为 | 迁移影响 |
| --- | --- | --- | --- |
| **Node.js 版本要求** | CI 停留在 EOL Node 14，`node-addon-api ^5` | **`Node.js >= 18.0.0`**，N-API v8，`node-addon-api ^8.3.0`，C++17 | 请确保运行环境为 Node 18 / 20 / 22 / 24 |
| **跨平台编译支持** | 含 `<windows.h>`、`strcpy_s`、无效 `-exceptions`，macOS/Linux 无法编译 | 完整支持 **macOS (arm64/x64)、Linux (libusb/hidraw)、Windows** | 无需再仅限 Windows 编译 |
| **异步方法实现** | `*Async` 方法实际在主线程**同步阻塞**，失败时既 `throw` 又 `reject(null)` | 全部迁移为真实 **`Napi::AsyncWorker`**，后台线程池执行，失败时仅 reject `Error` | 不再卡死 Electron / Node 事件循环；统一用 `try/catch (await ...)` 处理错误 |
| **设备断开 / 无响应处理** | `while (a_packet.err_code)` 忽略读取失败导致**死循环挂死** | 带超时重试上限（20 次 × 100ms），超时或断开立即返回错误码 | 应用不会再因拔线而永久假死 |
| **`0x0000` 通配符拦截** | 未校验，传入 `(0, 0)` 会让 `hid_open(0, 0)` 随机打开系统键鼠 | `NativeHidDevice.open()` 与 `hid_init_handle(vid, pid)` **拒绝 `0x0000`**（`open` 抛 `RangeError`，`hid_init_handle` 返回 `-1`） | 枚举全部设备请使用 `enumerateDevices()`；打开设备必须给出非零 VID/PID 或精确 `path` |
| **参数校验与内存安全** | 缺参或错误类型触发原生崩溃；`hmi_update_screen_data` 对栈数组执行 `delete[]` | 全量参数类型检查，抛出标准 `TypeError`/`RangeError`；修复栈 `delete[]`、链表 UAF、缓冲区溢出及内存泄漏 | 传入错误参数时需按标准 JS 异常处理 |
| **移除无效死代码** | `main.js` 导出未生效的 `setDriverType`；依赖未使用的 `string-random` | 移除 `setDriverType` 与 `string-random`；`main.js` 改用 `bindings('hidhandle')` 加载 | 如旧代码曾导入 `setDriverType`，直接删除该调用即可 |
| **npm 包体积瘦身** | 无 `files` 白名单，包体积高达 **28.4 MB**（含 `.abs`/`.hbin`/字体/IDE 配置） | 严格 `files` 白名单，包体积降至 **~150 kB**（缩小 **99.5%**） | 安装速度大幅提升；不再携带测试二进制与 `.idea`/`.vscode` 文件 |
| **TypeScript 类型定义** | 无 `.d.ts` 类型文件 | 内置完整 [`index.d.ts`](../index.d.ts)（含全部通用 API 与旧版 HMI API） | TypeScript 项目开箱即得完整代码补全与类型检查 |

---

## 4. 升级检查清单

1. 升级 Node.js 至 `>= 18.0.0`（推荐 Node 20 LTS 或 Node 22 LTS）。
2. 执行 `npm install` 重新编译原生模块（或运行 `npm run build`），并用 `npm test` 验证原生 `.node` 加载正常。
3. 若业务中捕获了 `update_screen_data_async` / `hid_write_file_async_handle` / `hmi_send_wifi_info_async_handle` 失败，确认已使用 `await` + `try/catch`（或 `.catch()`）接收标准的 `Error` 对象（不再是 `null`）。
4. 若旧代码仅用 `hid_init_handle(0, 0)` 检测是否存在任意 HID 设备，请改用 `enumerateDevices().length > 0`。
5. 如需接入新开发板，继续阅读 [多板端适配指南](./board-adaptation.zh-CN.md)。
