[English](CHANGELOG.md) | [简体中文](CHANGELOG.zh-CN.md)

# Changelog

All notable changes to `hid-handle` are documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/), and this project adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [1.28.0] - 2026-12-23

### Added
- **Upgraded `hidapi` & Raw Report Descriptor API**:
  - Upgraded vendored `hidapi` from `v0.10.1` to `v0.16.0` (official `libusb/hidapi` release), keeping only build-required sources and license files.
  - Added `NativeHidDevice.getReportDescriptor()` and `HidDevice.getReportDescriptor()` returning the raw HID Report Descriptor `Buffer`.
- **Event Streams, `AsyncIterator` & Serialized `request()` (`lib/hid-device.js`)**:
  - `HidDevice` now extends `EventEmitter` with `'data'`, `'error'`, and `'close'` events, auto-starting continuous non-blocking reads on `'data'` listener registration (`startReading()`, `stopReading()`, `pause()`, `resume()`, `isReading()`).
  - Added `[Symbol.asyncIterator]()` for `for await (const report of dev)` consumption.
  - Added serialized `dev.request(payload, options?)` with FIFO queueing, custom `match` predicate, and `timeoutMs` handling.
- **Zero-Code CLI (`bin/hid-handle.js`)**:
  - Exposed `"bin": { "hid-handle": "./bin/hid-handle.js" }` supporting `list`, `profiles`, `watch`, and `probe` commands (all with `--json` output).
- **Prebuilt Binaries & Strict TypeScript CI**:
  - Switched addon loader from `bindings` to `node-gyp-build` and added `prebuildify` (`npm run build:prebuild`) plus multi-platform prebuild matrix in `.github/workflows/release.yml` (macOS arm64/x64, Windows x64, Linux x64/arm64).
  - Added explicit `package.json` `"exports"` map, `tsconfig.json`, `types/typecheck.ts`, and `npm run typecheck` (`tsc --noEmit`) in CI.
  - Added `test/streaming-and-cli.test.js`.

### Changed
- Switched Linux default native target (`hidhandle`) in `binding.gyp` to `hidraw` (`hidapi/linux/hid.c` + `-ludev`), keeping `hidhandle_libusb` as an optional secondary target.
- Updated `index.d.ts` and all bilingual documentation (`README*`, `CHANGELOG*`, `docs/*`) for `v1.28.0`.

## [1.27.0] - 2026-12-23

### Added
- **Universal Multi-Device Native HID Core** (`src/generic_hid.h`, `src/generic_hid.cc`):
  - `enumerateDevices(vendorId?, productId?)` returning cross-platform USB HID descriptors (`path`, `vendorId`, `productId`, `serialNumber`, `releaseNumber`, `manufacturer`, `product`, `usagePage`, `usage`, `interfaceNumber`) with safe 2-byte UTF-16 (Windows) and 4-byte UTF-32 (macOS/Linux) `wchar_t` decoding.
  - `NativeHidDevice` (`Napi::ObjectWrap`) supporting concurrent multi-device handles via `openByPath()` and `open(vendorId, productId, serialNumber?)` (rejecting wildcard `0x0000` VID/PID), per-handle mutexes, real `Napi::AsyncWorker` `writeAsync`/`readAsync`, feature reports (`sendFeatureReport`/`getFeatureReport`), `setNonBlocking()`, `getDeviceInfo()`, and env cleanup teardown before `hid_exit()`.
- **High-Level Multi-Board JS/TS Layer** (`lib/`):
  - `lib/profiles.js`: Built-in `BUILT_IN_PROFILES` (`generic`, `sabbat-hmi`, `stm32-hid`, `esp32-hid`, `rp2040-hid`, `linux-gadget-hid`), `registerProfile()`, `getProfile()`, `listProfiles()`, `matchDeviceToProfile()`, plus `toBuffer()`, `formatReport()`, and `chunkPayload()` for arbitrary report sizes (6B/8B/64B/512B).
  - `lib/hid-device.js`: `HidDevice` class & `openDevice()` supporting path, VID/PID, profile, and interface/usagePage filters, profile-aware `writeReport`/`writeReportAsync`, and `Symbol.dispose`.
  - `lib/device-monitor.js`: `DeviceMonitor` (`EventEmitter`) emitting `'attach'` and `'detach'` hotplug events.
- **Tests, Examples & Bilingual Docs**:
  - Added `test/generic-hid.test.js` (live `enumerateDevices()`, error guards, profiles, chunking, mock `HidDevice`, `DeviceMonitor`).
  - Added `examples/list-devices.js`, `examples/generic-hid.js`, and `examples/watch-devices.js`.
  - Added full English (default) & Simplified Chinese (`*.zh-CN.md`) documentation (`README`, `CHANGELOG`, `CONTRIBUTING`, and `docs/{api,board-adaptation,migration}`).

### Changed
- Updated `main.js` and `index.d.ts` to export all universal multi-board APIs while preserving 100% backwards compatibility with all 21 legacy HMI exports.
- Updated `package.json` `"files"` to include `"lib/"`, `"README.zh-CN.md"`, `"CHANGELOG.md"`, `"CHANGELOG.zh-CN.md"`, and `"docs/"`.

## [1.26.0] - 2026-12-23

### Added
- Full TypeScript definitions in `index.d.ts` and MIT `LICENSE`.
- Clean JS binding loader (`loadBinding()`, `getBinding()`, `initHidHandle(vid?, pid?)`) using `bindings` with caching while keeping backwards-compatible `HidHandle()`.
- Built-in `node --test` unit test suites (`test/binding.test.js`, `test/wrapper.test.js`) and sanitized CLI demos in `examples/`.
- Modern GitHub Actions workflows: `.github/workflows/ci.yml` (`actions/checkout@v4`, `setup-node@v4`, Node 18/20/22 × Ubuntu/macOS/Windows) and tag-triggered `.github/workflows/release.yml` (`--provenance`).

### Changed
- Upgraded `node-addon-api` to `^8.3.0`, enabled C++17 and `NAPI_VERSION=8`, and raised minimum Node.js engine to `>= 18.0.0`.
- Refactored `hid_write_file_async_handle`, `hmi_send_wifi_info_async_handle`, `update_screen_data_async`, and `testAsync` into real `Napi::AsyncWorker` implementations.
- Added strict `"files"` whitelist in `package.json`, reducing published npm tarball size by ~99.5% (28.4 MB -> ~140 kB).

### Fixed
- **Cross-platform compilation**: Removed Windows-only headers (`<windows.h>`, `<hidsdi.h>`, etc.) and MSVC-only `strcpy_s` from shared C++ files; replaced `GetTickCount64()` with `std::chrono::steady_clock`; fixed `wchar_t` UTF-8 conversion on macOS/Linux; fixed `binding.gyp` (`-fexceptions`, deduplicated Windows sources, Linux `hidhandle_raw` sources, unified `MACOSX_DEPLOYMENT_TARGET`).
- **Critical memory & hang bugs**: Fixed stack `delete[] control_buff` crash and `elem_id = 0` overwrite in `src/hidhandle.cc`; fixed use-after-free in `hmi_page_del_all_elem()`; fixed `slist_insert()` NULL deref and inverted `slist_contains()`; replaced infinite HID disconnect/timeout read loops with bounded retries; added bounds/path-traversal checks in `hmi_packet.cc` and JS argument validation in `src/export.cc`; guarded global HID handle with `std::mutex` and registered `napi_add_env_cleanup_hook`.
- **Repo hygiene**: Removed committed binary firmware (`.abs`), `.hbin` artifacts, commercial fonts from npm payload, IDE configs (`.idea/`, `.vscode/`), hardcoded Windows paths, and hardcoded Wi-Fi credentials.

### Removed
- Removed unused `string-random` runtime dependency, dead `setDriverType` export, broken legacy `.github/workflows/action.yml` (Node 14), and non-portable hardcoded `test/*.js` scripts.

## [1.25.1] - 2023-09-08

### Changed
- Disabled experimental `StartDeviceStatusListener` / `DeviceStatusListenerThread` export in `src/export.cc` (`4776bab`).
- Subsequent repository cleanup commits (`dd3db45`..`0e408ef`, 2023-09-25) removed root `product_sabbat_dual.abs`.

## [1.25.0] - 2023-09-08

### Changed
- Removed vendored `cJSON.c` / `cJSON.h` and refactored JSON serialization in `src/hmi/hmi_packet.cc` (`6938763`).

## [1.24.1] - 2023-09-08

### Added
- Added `update_screen_data_async` wrapper (`5679a80`) and experimental device status listener (`579e0a1`).

### Fixed
- Fixed JSON packet formatting issues (`1fe8c2e`) and HMI field ordering (`1186477`).
