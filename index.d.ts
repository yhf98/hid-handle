/// <reference types="node" />
import { EventEmitter } from 'node:events';

export interface DeviceInfo {
  manufact: string;
  product: string;
  serial_num: string;
  indexed: string;
}

export interface NativeDeviceStrings {
  manufacturer: string;
  product: string;
  serialNumber: string;
}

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

export interface OpenDeviceOptions extends DeviceFilter {}

export interface ReportFormatOptions {
  reportId?: number | null | false;
  reportSize?: number;
  pad?: boolean;
}

export interface ReadLoopOptions {
  maxLength?: number;
  timeoutMs?: number;
}

export interface RequestOptions {
  timeoutMs?: number;
  maxLength?: number;
  match?: (report: Buffer) => boolean;
  reportId?: number | null | false;
  reportSize?: number;
  pad?: boolean;
  raw?: boolean;
}

export type ReportInput = Buffer | Uint8Array | number[] | string;
export type BinaryInput = ReportInput;

export interface NativeHidDevice {
  isOpen(): boolean;
  close(): void;
  write(data: Buffer | Uint8Array): number;
  writeAsync(data: Buffer | Uint8Array): Promise<number>;
  read(maxLength?: number, timeoutMs?: number): Buffer;
  readAsync(maxLength?: number, timeoutMs?: number): Promise<Buffer>;
  sendFeatureReport(data: Buffer | Uint8Array): number;
  getFeatureReport(reportId: number, length?: number): Buffer;
  setNonBlocking(nonblock: boolean): void;
  getDeviceInfo(): NativeDeviceStrings;
  getReportDescriptor(): Buffer;
}

export interface NativeHidDeviceConstructor {
  openByPath(path: string): NativeHidDevice;
  open(vendorId: number, productId: number, serialNumber?: string): NativeHidDevice;
}

export interface ObjAttr {
  obj_id: number;
  obj_type: number;
  obj_name?: string;
  obj_wifi_name?: string;
  obj_wifi_pass?: string;
  obj_x?: number;
  obj_y?: number;
  obj_w?: number;
  obj_h?: number;
  obj_opa?: number;
  obj_r?: number;
  obj_g?: number;
  obj_b?: number;
  obj_opa_2?: number;
  obj_r_2?: number;
  obj_g_2?: number;
  obj_b_2?: number;
  obj_opa_3?: number;
  obj_r_3?: number;
  obj_g_3?: number;
  obj_b_3?: number;
  obj_font_name?: string;
  obj_font_size?: number;
  obj_font_r?: number;
  obj_font_g?: number;
  obj_font_b?: number;
  obj_val_flag?: number;
  obj_rise_r?: number;
  obj_rise_g?: number;
  obj_rise_b?: number;
  obj_fall_r?: number;
  obj_fall_g?: number;
  obj_fall_b?: number;
  obj_range_min?: number;
  obj_range_max?: number;
  obj_angle_range?: number;
  obj_rotation?: number;
  obj_width?: number;
  obj_progress_interval?: number;
  obj_progress_name?: string[];
  obj_rule_name?: string[];
  obj_point_x_num?: number;
  obj_point_y_num?: number;
  obj_time?: number;
  obj_var?: number[];
  obj_event?: number;
  obj_action?: number;
  obj_data?: string;
  obj_reserve?: string;
  obj_url?: string;
  obj_field?: string;
  obj_align_reserve?: string;
  obj_is_stock?: number;
}

export interface HidHandleBinding {
  // Universal multi-device HID exports
  enumerateDevices(vendorId?: number, productId?: number): EnumeratedHidDevice[];
  NativeHidDevice: NativeHidDeviceConstructor;

  // Legacy HMI companion display exports (preserved 100% backwards-compatible)
  hid_write_file_handle(localFilePath: string, remoteFileName: string, fileType: number): number;
  hid_write_file_async_handle(
    localFilePath: string,
    remoteFileName: string,
    fileType: number
  ): Promise<number>;
  hid_write_buff_handle(buffer: string | Buffer, length: number, fileType: number): number;
  hid_io_control_handle(cmd: number, target: string, data: string, dataLen: number): number;
  hmi_send_wifi_info_handle(wifiName: string, wifiPassword: string): number;
  hmi_send_wifi_info_async_handle(wifiName: string, wifiPassword: string): Promise<number>;
  generate_ui_handle(
    elements: ObjAttr[],
    pkgPath: string,
    wifiName: string,
    wifiPwd: string
  ): number;
  hmi_page_update_elem_var_handle(): number;
  hmi_unpacket_file_handle(filepath: string, outPath: string): number;
  hmi_update_obj_var_handle(): number;
  hmi_update_screen_data(elemId: number, data: string, dataLen?: number): number;
  hmi_batch_update_screen_data(elements: ObjAttr[]): number;
  update_screen_data_async(elements: ObjAttr[]): Promise<number>;
  hmi_create_obj_test_handle(): number;
  test_handle(): number;
  testAsync(): Promise<string>;
  hid_init_handle(vid?: number, pid?: number): number;
  initHidHandle?: (vid?: number, pid?: number) => number;
  get_device_info(): DeviceInfo;
  format_device_handle(): number;
  test_fresh_handle(): number;
}

export class HidDevice extends EventEmitter {
  meta: Partial<EnumeratedHidDevice>;
  profile: BoardProfile;

  constructor(
    nativeHandle: NativeHidDevice,
    meta?: Partial<EnumeratedHidDevice>,
    profile?: BoardProfile | null
  );

  static open(
    options: string | OpenDeviceOptions,
    context?: { binding?: HidHandleBinding }
  ): HidDevice;

  isOpen(): boolean;
  close(): void;
  getInfo(): NativeDeviceStrings;
  getReportDescriptor(): Buffer;

  write(data: ReportInput): number;
  writeAsync(data: ReportInput): Promise<number>;
  writeReport(payload: ReportInput, opts?: ReportFormatOptions): number;
  writeReportAsync(payload: ReportInput, opts?: ReportFormatOptions): Promise<number>;
  read(maxLength?: number, timeoutMs?: number): Buffer;
  readAsync(maxLength?: number, timeoutMs?: number): Promise<Buffer>;
  sendFeatureReport(data: ReportInput): number;
  getFeatureReport(reportId: number, length?: number): Buffer;
  setNonBlocking(enabled: boolean): void;

  startReading(options?: ReadLoopOptions): this;
  stopReading(): this;
  pause(): this;
  resume(): this;
  isReading(): boolean;
  request(payload: ReportInput, options?: RequestOptions): Promise<Buffer>;

  [Symbol.asyncIterator](): AsyncIterableIterator<Buffer>;

  on(event: 'data', listener: (report: Buffer) => void): this;
  on(event: 'error', listener: (err: Error) => void): this;
  on(event: 'close', listener: () => void): this;
  on(event: string | symbol, listener: (...args: any[]) => void): this;

  once(event: 'data', listener: (report: Buffer) => void): this;
  once(event: 'error', listener: (err: Error) => void): this;
  once(event: 'close', listener: () => void): this;
  once(event: string | symbol, listener: (...args: any[]) => void): this;

  off(event: 'data', listener: (report: Buffer) => void): this;
  off(event: 'error', listener: (err: Error) => void): this;
  off(event: 'close', listener: () => void): this;
  off(event: string | symbol, listener: (...args: any[]) => void): this;

  addListener(event: 'data', listener: (report: Buffer) => void): this;
  addListener(event: 'error', listener: (err: Error) => void): this;
  addListener(event: 'close', listener: () => void): this;
  addListener(event: string | symbol, listener: (...args: any[]) => void): this;

  removeListener(event: 'data', listener: (report: Buffer) => void): this;
  removeListener(event: 'error', listener: (err: Error) => void): this;
  removeListener(event: 'close', listener: () => void): this;
  removeListener(event: string | symbol, listener: (...args: any[]) => void): this;
}

export interface DeviceMonitorOptions {
  filter?: DeviceFilter | null;
  intervalMs?: number;
  enumerateFn?: () => EnumeratedHidDevice[];
  unref?: boolean;
  emitInitial?: boolean;
}

export class DeviceMonitor extends EventEmitter {
  constructor(options?: DeviceMonitorOptions);
  start(): this;
  stop(): this;
  isRunning(): boolean;
  pollNow(emitEvents?: boolean): EnumeratedHidDevice[];
  getConnectedDevices(): EnumeratedHidDevice[];

  on(event: 'attach', listener: (device: EnumeratedHidDevice) => void): this;
  on(event: 'detach', listener: (device: EnumeratedHidDevice) => void): this;
  on(event: 'error', listener: (err: Error) => void): this;
  on(event: string | symbol, listener: (...args: any[]) => void): this;
}

export const BUILT_IN_PROFILES: Readonly<Record<string, Readonly<BoardProfile>>>;

export function registerProfile(profile: Partial<BoardProfile> & { id: string }): BoardProfile;
export function getProfile(id: string): BoardProfile | null;
export function listProfiles(): BoardProfile[];
export function matchDeviceToProfile(deviceInfo: Partial<EnumeratedHidDevice>): BoardProfile;

export function toBuffer(data: ReportInput): Buffer;
export function formatReport(payload: ReportInput, options?: ReportFormatOptions): Buffer;
export function chunkPayload(payload: ReportInput, options?: ReportFormatOptions): Buffer[];

export function enumerateDevices(): EnumeratedHidDevice[];
export function enumerateDevices(vendorId: number, productId?: number): EnumeratedHidDevice[];
export function enumerateDevices(filter: DeviceFilter): EnumeratedHidDevice[];

export function findDevices(filter?: DeviceFilter): EnumeratedHidDevice[];
export function openDevice(options: string | OpenDeviceOptions): HidDevice;

export function loadBinding(): HidHandleBinding;
export function getBinding(): HidHandleBinding;
export function HidHandle(): Promise<HidHandleBinding>;
export function initHidHandle(vid?: number, pid?: number): number;
