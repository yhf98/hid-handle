import {
  BUILT_IN_PROFILES,
  DeviceMonitor,
  HidDevice,
  HidHandle,
  chunkPayload,
  enumerateDevices,
  findDevices,
  formatReport,
  getBinding,
  getProfile,
  initHidHandle,
  listProfiles,
  loadBinding,
  matchDeviceToProfile,
  openDevice,
  registerProfile,
  toBuffer,
  type BoardProfile,
  type DeviceInfo,
  type EnumeratedHidDevice,
  type HidHandleBinding,
  type NativeDeviceStrings,
  type ObjAttr,
  type ReadLoopOptions,
  type RequestOptions,
} from '..';

// Type-only compile checks — never executed at runtime
export async function verifyUniversalAndStreamingTypes(): Promise<void> {
  const allDevices: EnumeratedHidDevice[] = enumerateDevices();
  const byVidPid: EnumeratedHidDevice[] = enumerateDevices(0x0483, 0x5750);
  const byFilter: EnumeratedHidDevice[] = findDevices({
    profile: 'stm32-hid',
    usagePage: 0xff00,
    manufacturer: /STM/i,
  });

  const builtIn: Readonly<BoardProfile> = BUILT_IN_PROFILES['stm32-hid'];
  const custom: BoardProfile = registerProfile({
    id: 'typed-custom',
    vendorId: 0x1209,
    productId: 0x0001,
    reportSize: 8,
    reportId: 0,
    padReports: true,
  });
  const lookedUp: BoardProfile | null = getProfile(custom.id);
  const profiles: BoardProfile[] = listProfiles();
  const matched: BoardProfile = matchDeviceToProfile(allDevices[0] || byVidPid[0] || byFilter[0]);

  const rawBuf: Buffer = toBuffer('PING');
  const framed: Buffer = formatReport([0x01, 0x02], { reportId: 0, reportSize: 64, pad: true });
  const chunks: Buffer[] = chunkPayload(rawBuf, { reportId: null, reportSize: 8, pad: true });

  const dev: HidDevice = openDevice({ profile: matched, path: '/dev/hidraw0' });
  const info: NativeDeviceStrings = dev.getInfo();
  const descriptor: Buffer = dev.getReportDescriptor();

  const readOpts: ReadLoopOptions = { maxLength: 64, timeoutMs: 100 };
  dev.startReading(readOpts).pause().resume().stopReading();
  const reading: boolean = dev.isReading();

  const onData = (report: Buffer): void => {
    void report.length;
  };
  const onErr = (err: Error): void => {
    void err.message;
  };
  const onClose = (): void => {};

  dev
    .on('data', onData)
    .once('error', onErr)
    .addListener('close', onClose)
    .off('data', onData)
    .removeListener('close', onClose);

  const reqOpts: RequestOptions = {
    timeoutMs: 1000,
    maxLength: 64,
    match: (pkt: Buffer) => pkt.length > 0 && pkt[0] === 0xaa,
    reportId: 0,
    reportSize: 64,
    pad: true,
    raw: false,
  };
  const reply: Buffer = await dev.request([0x01, 0x02], reqOpts);

  for await (const packet of dev) {
    const _byte: number = packet[0];
    void _byte;
    break;
  }

  const monitor = new DeviceMonitor({ filter: { vendorId: 0x0483 }, intervalMs: 500, unref: true });
  monitor.on('attach', (d: EnumeratedHidDevice) => void d.path);
  monitor.on('detach', (d: EnumeratedHidDevice) => void d.path);
  monitor.start().stop();

  void [builtIn, lookedUp, profiles, framed, chunks, info, descriptor, reading, reply];
}

export async function verifyLegacyHmiTypes(): Promise<void> {
  const b1: HidHandleBinding = loadBinding();
  const b2: HidHandleBinding = getBinding();
  const b3: HidHandleBinding = await HidHandle();
  const state: number = initHidHandle(0x264a, 0x232a);
  const devInfo: DeviceInfo = b1.get_device_info();

  const elems: ObjAttr[] = [{ obj_id: 1, obj_type: 1, obj_name: 'label_1', obj_data: 'OK' }];
  const syncCode: number = b2.hmi_batch_update_screen_data(elems);
  const asyncCode: number = await b3.update_screen_data_async(elems);
  const wifiRes: number = await b3.hmi_send_wifi_info_async_handle('ssid', 'pass');
  const writeRes: number = await b3.hid_write_file_async_handle('a.hbin', 'a.hbin', 9);
  const testRes: string = await b3.testAsync();
  const nativeDev = b1.NativeHidDevice.openByPath('/dev/hidraw0');
  const nativeDesc: Buffer = nativeDev.getReportDescriptor();
  nativeDev.close();

  void [state, devInfo, syncCode, asyncCode, wifiRes, writeRes, testRes, nativeDesc];
}
