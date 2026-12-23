'use strict';

const { EventEmitter } = require('node:events');
const { matchesDeviceFilter, resolveProfileOption } = require('./hid-device');

/**
 * Polling-based USB HID hotplug monitor emitting `'attach'` and `'detach'` events.
 */
class DeviceMonitor extends EventEmitter {
  /**
   * @param {{
   *   filter?: object | null,
   *   intervalMs?: number,
   *   enumerateFn?: () => Array<object>,
   *   unref?: boolean,
   *   emitInitial?: boolean,
   * }} [options]
   */
  constructor(options = {}) {
    super();
    const {
      filter = null,
      intervalMs = 1000,
      enumerateFn = null,
      unref = true,
      emitInitial = false,
    } = options || {};

    if (!Number.isFinite(intervalMs) || intervalMs < 20) {
      throw new RangeError('intervalMs must be a finite number >= 20');
    }

    this._filter = filter ? { ...filter } : null;
    this._intervalMs = intervalMs;
    this._enumerateFn = enumerateFn;
    this._unref = Boolean(unref);
    this._emitInitial = Boolean(emitInitial);

    /** @type {Map<string, object>} */
    this._known = new Map();
    /** @type {NodeJS.Timeout | null} */
    this._timer = null;
    this._initialized = false;
  }

  _deviceKey(dev) {
    if (dev && typeof dev.path === 'string' && dev.path.length > 0) {
      return dev.path;
    }
    return `${dev.vendorId || 0}:${dev.productId || 0}:${dev.serialNumber || ''}:${dev.interfaceNumber ?? -1}`;
  }

  _listFiltered() {
    let devices;
    if (typeof this._enumerateFn === 'function') {
      devices = this._enumerateFn();
    } else {
      const main = require('../main');
      devices = main.enumerateDevices(this._filter || undefined);
      return Array.isArray(devices) ? devices : [];
    }

    if (!Array.isArray(devices)) {
      return [];
    }
    if (!this._filter) {
      return devices;
    }

    let resolvedFilter = this._filter;
    if (this._filter.profile) {
      const profile = resolveProfileOption(this._filter.profile);
      resolvedFilter = {
        ...(profile && profile.vendorId !== undefined ? { vendorId: profile.vendorId } : {}),
        ...(profile && profile.productId !== undefined ? { productId: profile.productId } : {}),
        ...this._filter,
      };
    }

    return devices.filter((dev) => matchesDeviceFilter(dev, resolvedFilter));
  }

  /**
   * Perform a single enumeration pass and emit `'attach'` / `'detach'` diffs.
   *
   * @param {boolean} [emitEvents=true]
   * @returns {object[]} Currently connected matching devices
   */
  pollNow(emitEvents = true) {
    let list;
    try {
      list = this._listFiltered();
    } catch (err) {
      if (this.listenerCount('error') > 0) {
        this.emit('error', err);
      }
      return this.getConnectedDevices();
    }

    const current = new Map();
    for (const dev of list) {
      current.set(this._deviceKey(dev), dev);
    }

    // Detect newly attached devices
    for (const [key, dev] of current.entries()) {
      if (!this._known.has(key)) {
        this._known.set(key, dev);
        if (emitEvents) {
          this.emit('attach', dev);
        }
      } else {
        this._known.set(key, dev);
      }
    }

    // Detect detached devices
    for (const [key, dev] of Array.from(this._known.entries())) {
      if (!current.has(key)) {
        this._known.delete(key);
        if (emitEvents) {
          this.emit('detach', dev);
        }
      }
    }

    return Array.from(this._known.values());
  }

  start() {
    if (this._timer) {
      return this;
    }
    this._initialized = true;
    this.pollNow(this._emitInitial);

    this._timer = setInterval(() => {
      this.pollNow(true);
    }, this._intervalMs);

    if (this._unref && typeof this._timer.unref === 'function') {
      this._timer.unref();
    }
    return this;
  }

  stop() {
    if (this._timer) {
      clearInterval(this._timer);
      this._timer = null;
    }
    return this;
  }

  isRunning() {
    return this._timer !== null;
  }

  getConnectedDevices() {
    return Array.from(this._known.values());
  }
}

module.exports = {
  DeviceMonitor,
};
