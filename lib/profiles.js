'use strict';

/**
 * Built-in USB HID board profiles and report framing/chunking utilities.
 *
 * Works across arbitrary microcontroller & embedded Linux USB HID boards:
 * STM32, ESP32-S2/S3, RP2040/Pico, Linux ConfigFS USB Gadgets (MaixCAM2 /
 * PineaCAM / Raspberry Pi), custom vendor HID boards, and Sabbat HMI displays.
 */

const BUILT_IN_PROFILES = Object.freeze({
  generic: Object.freeze({
    id: 'generic',
    name: 'Generic USB HID Device',
    reportSize: 64,
    reportId: 0,
    padReports: true,
  }),
  'sabbat-hmi': Object.freeze({
    id: 'sabbat-hmi',
    name: 'Sabbat HMI Companion Display',
    vendorId: 0x264a,
    productId: 0x232a,
    reportSize: 64,
    reportId: 0,
    padReports: true,
  }),
  'stm32-hid': Object.freeze({
    id: 'stm32-hid',
    name: 'STM32 Custom HID',
    vendorId: 0x0483,
    reportSize: 64,
    reportId: 0,
    padReports: true,
  }),
  'esp32-hid': Object.freeze({
    id: 'esp32-hid',
    name: 'ESP32-S2/S3 USB HID',
    vendorId: 0x303a,
    reportSize: 64,
    reportId: 0,
    padReports: true,
  }),
  'rp2040-hid': Object.freeze({
    id: 'rp2040-hid',
    name: 'Raspberry Pi Pico / RP2040 HID',
    vendorId: 0x2e8a,
    reportSize: 64,
    reportId: 0,
    padReports: true,
  }),
  'linux-gadget-hid': Object.freeze({
    id: 'linux-gadget-hid',
    name: 'Linux ConfigFS USB HID Gadget (MaixCAM2/PineaCAM/RPi)',
    reportSize: 64,
    reportId: 0,
    padReports: false,
  }),
});

/** @type {Map<string, Record<string, any>>} */
const profileRegistry = new Map();
for (const [id, profile] of Object.entries(BUILT_IN_PROFILES)) {
  profileRegistry.set(id, { ...profile });
}

/**
 * Register (or update) a custom USB HID board profile.
 *
 * @param {object} profile
 * @returns {object} Normalized registered profile copy
 */
function registerProfile(profile) {
  if (!profile || typeof profile !== 'object') {
    throw new TypeError('profile must be an object');
  }
  if (typeof profile.id !== 'string' || !profile.id.trim()) {
    throw new TypeError('profile.id must be a non-empty string');
  }
  const reportSize = profile.reportSize === undefined ? 64 : profile.reportSize;
  if (!Number.isInteger(reportSize) || reportSize < 1) {
    throw new RangeError('profile.reportSize must be a positive integer');
  }

  const normalized = {
    ...profile,
    id: profile.id.trim(),
    name: typeof profile.name === 'string' && profile.name.trim() ? profile.name.trim() : profile.id.trim(),
    reportSize,
    reportId: profile.reportId === undefined ? 0 : profile.reportId,
    padReports: profile.padReports === undefined ? true : Boolean(profile.padReports),
  };

  profileRegistry.set(normalized.id, normalized);
  return { ...normalized };
}

/**
 * Retrieve a registered profile by ID, or `null` if not found.
 *
 * @param {string} id
 * @returns {object | null}
 */
function getProfile(id) {
  if (typeof id !== 'string') {
    return null;
  }
  const found = profileRegistry.get(id);
  return found ? { ...found } : null;
}

/**
 * Return all registered board profiles.
 *
 * @returns {object[]}
 */
function listProfiles() {
  return Array.from(profileRegistry.values(), (p) => ({ ...p }));
}

/**
 * Match a HID device descriptor against registered board profiles.
 * Prefers exact VID+PID matches, then VID-only matches, then Linux Gadget heuristics,
 * and falls back to the `generic` profile.
 *
 * @param {object} deviceInfo
 * @returns {object}
 */
function matchDeviceToProfile(deviceInfo) {
  const generic = getProfile('generic') || { ...BUILT_IN_PROFILES.generic };
  if (!deviceInfo || typeof deviceInfo !== 'object') {
    return generic;
  }

  let bestProfile = null;
  let bestScore = 0;

  for (const profile of profileRegistry.values()) {
    if (profile.id === 'generic') {
      continue;
    }

    let score = 0;
    if (profile.vendorId !== undefined) {
      if (deviceInfo.vendorId !== profile.vendorId) {
        continue;
      }
      score += 10;
    }
    if (profile.productId !== undefined) {
      if (deviceInfo.productId !== profile.productId) {
        continue;
      }
      score += 20;
    }
    if (profile.usagePage !== undefined) {
      if (deviceInfo.usagePage !== profile.usagePage) {
        continue;
      }
      score += 5;
    }
    if (profile.usage !== undefined) {
      if (deviceInfo.usage !== profile.usage) {
        continue;
      }
      score += 5;
    }
    if (profile.interfaceNumber !== undefined) {
      if (deviceInfo.interfaceNumber !== profile.interfaceNumber) {
        continue;
      }
      score += 3;
    }

    if (score > bestScore) {
      bestScore = score;
      bestProfile = profile;
    }
  }

  if (bestProfile) {
    return { ...bestProfile };
  }

  // Heuristic match for Linux ConfigFS USB HID Gadget devices (MaixCAM2 / PineaCAM / RPi)
  const text = `${deviceInfo.manufacturer || ''} ${deviceInfo.product || ''}`.toLowerCase();
  if (
    text.includes('linux') ||
    text.includes('gadget') ||
    text.includes('configfs') ||
    text.includes('maixcam') ||
    text.includes('pineacam') ||
    text.includes('sipeed')
  ) {
    return getProfile('linux-gadget-hid') || generic;
  }

  return generic;
}

/**
 * Convert `Buffer | Uint8Array | number[] | string` (UTF-8) to a Node.js `Buffer`.
 *
 * @param {Buffer | Uint8Array | number[] | string} data
 * @returns {Buffer}
 */
function toBuffer(data) {
  if (Buffer.isBuffer(data)) {
    return data;
  }
  if (data instanceof Uint8Array) {
    return Buffer.from(data.buffer, data.byteOffset, data.byteLength);
  }
  if (Array.isArray(data)) {
    for (let i = 0; i < data.length; i++) {
      const v = data[i];
      if (!Number.isInteger(v) || v < 0 || v > 255) {
        throw new TypeError(`Invalid byte value at index ${i}: expected integer 0..255`);
      }
    }
    return Buffer.from(data);
  }
  if (typeof data === 'string') {
    return Buffer.from(data, 'utf8');
  }
  throw new TypeError('Expected Buffer, Uint8Array, number[], or string');
}

/**
 * Format a single HID report with optional leading report ID byte and zero-padding.
 *
 * @param {Buffer | Uint8Array | number[] | string} payload
 * @param {{ reportId?: number | null | false, reportSize?: number, pad?: boolean }} [options]
 * @returns {Buffer}
 */
function formatReport(payload, options = {}) {
  const { reportId = 0, reportSize = 64, pad = true } = options || {};
  if (!Number.isInteger(reportSize) || reportSize < 1) {
    throw new RangeError('reportSize must be a positive integer');
  }

  const buf = toBuffer(payload);
  if (buf.length > reportSize) {
    throw new RangeError(`Payload length (${buf.length}) exceeds reportSize (${reportSize})`);
  }

  const includeReportId = reportId !== null && reportId !== false && reportId !== undefined;
  const bodyLength = pad ? reportSize : buf.length;
  const out = Buffer.alloc((includeReportId ? 1 : 0) + bodyLength);

  let offset = 0;
  if (includeReportId) {
    if (!Number.isInteger(reportId) || reportId < 0 || reportId > 255) {
      throw new RangeError('reportId must be an integer 0..255, null, or false');
    }
    out[0] = reportId & 0xff;
    offset = 1;
  }

  buf.copy(out, offset);
  return out;
}

/**
 * Split an arbitrary payload into an array of fixed-size HID reports.
 * Supports any device report size (e.g., 6B, 8B, 64B, 512B).
 *
 * @param {Buffer | Uint8Array | number[] | string} payload
 * @param {{ reportId?: number | null | false, reportSize?: number, pad?: boolean }} [options]
 * @returns {Buffer[]}
 */
function chunkPayload(payload, options = {}) {
  const { reportId = 0, reportSize = 64, pad = true } = options || {};
  if (!Number.isInteger(reportSize) || reportSize < 1) {
    throw new RangeError('reportSize must be a positive integer');
  }

  const buf = toBuffer(payload);
  if (buf.length === 0) {
    return [formatReport(buf, { reportId, reportSize, pad })];
  }

  const reports = [];
  for (let offset = 0; offset < buf.length; offset += reportSize) {
    const slice = buf.subarray(offset, offset + reportSize);
    reports.push(formatReport(slice, { reportId, reportSize, pad }));
  }
  return reports;
}

module.exports = {
  BUILT_IN_PROFILES,
  registerProfile,
  getProfile,
  listProfiles,
  matchDeviceToProfile,
  toBuffer,
  formatReport,
  chunkPayload,
};
