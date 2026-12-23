'use strict';

const nodeGypBuild = require('node-gyp-build');
const {
  BUILT_IN_PROFILES,
  registerProfile,
  getProfile,
  listProfiles,
  matchDeviceToProfile,
  toBuffer,
  formatReport,
  chunkPayload,
} = require('./lib/profiles');
const {
  HidDevice,
  matchesDeviceFilter,
  resolveProfileOption,
} = require('./lib/hid-device');
const { DeviceMonitor } = require('./lib/device-monitor');

/** @type {import('./index').HidHandleBinding | null} */
let cachedBinding = null;

/**
 * Synchronously load (and cache) the compiled native N-API addon.
 * Uses `node-gyp-build` so `prebuilds/`, `build/Release/`, and `build/Debug/`
 * all resolve seamlessly with zero-compile installs when prebuilds are present.
 *
 * @returns {import('./index').HidHandleBinding}
 */
function loadBinding() {
  if (cachedBinding) {
    return cachedBinding;
  }

  try {
    cachedBinding = nodeGypBuild(__dirname);
    return cachedBinding;
  } catch (err) {
    const message = [
      'Failed to load the native "hidhandle" addon.',
      'Make sure the native module has been compiled for your Node.js version by running:',
      '  npm run build',
      `Original error: ${err && err.message ? err.message : String(err)}`,
    ].join('\n');
    const wrapped = new Error(message);
    wrapped.cause = err;
    throw wrapped;
  }
}

/**
 * Alias for `loadBinding()` returning the cached native binding synchronously.
 *
 * @returns {import('./index').HidHandleBinding}
 */
function getBinding() {
  return loadBinding();
}

/**
 * Backwards-compatible async accessor returning a Promise that resolves
 * to the cached native HID addon exports object.
 *
 * @returns {Promise<import('./index').HidHandleBinding>}
 */
async function HidHandle() {
  return loadBinding();
}

/**
 * Initialize or probe the legacy HMI USB HID handle with optional VID/PID overrides.
 *
 * @param {number} [vid] Optional USB Vendor ID (default: 0x264a)
 * @param {number} [pid] Optional USB Product ID (default: 0x232a)
 * @returns {number} Status code (0 on success, negative on error)
 */
function initHidHandle(vid, pid) {
  const native = loadBinding();
  const fn = typeof native.initHidHandle === 'function'
    ? native.initHidHandle
    : native.hid_init_handle;
  if (vid !== undefined && pid !== undefined) {
    return fn(vid, pid);
  }
  if (vid !== undefined) {
    return fn(vid);
  }
  return fn();
}

/**
 * Enumerate connected USB HID devices across macOS, Windows, and Linux.
 *
 * Supports:
 * - `enumerateDevices()` -> all connected HID devices
 * - `enumerateDevices(0x0483, 0x5750)` -> filtered by VID/PID
 * - `enumerateDevices({ vendorId, productId, usagePage, usage, interfaceNumber, manufacturer, product, profile })`
 *
 * @param {number | object} [filterOrVid]
 * @param {number} [pid]
 * @returns {import('./index').EnumeratedHidDevice[]}
 */
function enumerateDevices(filterOrVid, pid) {
  const native = loadBinding();

  if (filterOrVid === undefined || filterOrVid === null) {
    return native.enumerateDevices(0, 0);
  }

  if (typeof filterOrVid === 'number') {
    const productId = typeof pid === 'number' ? pid : 0;
    return native.enumerateDevices(filterOrVid, productId);
  }

  if (typeof filterOrVid === 'object') {
    const profile = filterOrVid.profile ? resolveProfileOption(filterOrVid.profile) : null;
    const resolvedFilter = {
      ...(profile && profile.vendorId !== undefined ? { vendorId: profile.vendorId } : {}),
      ...(profile && profile.productId !== undefined ? { productId: profile.productId } : {}),
      ...filterOrVid,
    };
    const vid = typeof resolvedFilter.vendorId === 'number' ? resolvedFilter.vendorId : 0;
    const prodId = typeof resolvedFilter.productId === 'number' ? resolvedFilter.productId : 0;
    const list = native.enumerateDevices(vid, prodId);
    return list.filter((dev) => matchesDeviceFilter(dev, resolvedFilter));
  }

  throw new TypeError('enumerateDevices expects optional (vendorId, productId) numbers or a filter object');
}

/**
 * Find connected USB HID devices matching a filter object or board profile.
 *
 * @param {object} [filter]
 * @returns {import('./index').EnumeratedHidDevice[]}
 */
function findDevices(filter) {
  return enumerateDevices(filter || undefined);
}

/**
 * Open any USB HID device by OS path, VID/PID(/serial), board profile, or filter.
 *
 * @param {string | import('./index').OpenDeviceOptions} options
 * @returns {HidDevice}
 */
function openDevice(options) {
  return HidDevice.open(options, { binding: loadBinding() });
}

module.exports = {
  // Universal multi-board HID APIs
  enumerateDevices,
  findDevices,
  openDevice,
  HidDevice,
  DeviceMonitor,
  BUILT_IN_PROFILES,
  registerProfile,
  getProfile,
  listProfiles,
  matchDeviceToProfile,
  formatReport,
  chunkPayload,
  toBuffer,

  // Legacy & low-level binding exports (100% backwards-compatible)
  HidHandle,
  loadBinding,
  getBinding,
  initHidHandle,
};
