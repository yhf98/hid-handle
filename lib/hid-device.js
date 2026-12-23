'use strict';

const { EventEmitter } = require('node:events');
const {
  getProfile,
  matchDeviceToProfile,
  toBuffer,
  formatReport,
} = require('./profiles');

/**
 * Check whether a HID device descriptor matches a filter object.
 *
 * @param {object} device
 * @param {object} filter
 * @returns {boolean}
 */
function matchesDeviceFilter(device, filter) {
  if (!filter || typeof filter !== 'object') {
    return true;
  }

  if (filter.path !== undefined && device.path !== filter.path) {
    return false;
  }
  if (filter.vendorId !== undefined && filter.vendorId !== 0 && device.vendorId !== filter.vendorId) {
    return false;
  }
  if (filter.productId !== undefined && filter.productId !== 0 && device.productId !== filter.productId) {
    return false;
  }
  if (filter.serialNumber !== undefined && device.serialNumber !== filter.serialNumber) {
    return false;
  }
  if (filter.usagePage !== undefined && device.usagePage !== filter.usagePage) {
    return false;
  }
  if (filter.usage !== undefined && device.usage !== filter.usage) {
    return false;
  }
  if (filter.interfaceNumber !== undefined && device.interfaceNumber !== filter.interfaceNumber) {
    return false;
  }
  if (filter.manufacturer !== undefined) {
    const val = String(device.manufacturer || '');
    if (filter.manufacturer instanceof RegExp) {
      if (!filter.manufacturer.test(val)) return false;
    } else if (!val.toLowerCase().includes(String(filter.manufacturer).toLowerCase())) {
      return false;
    }
  }
  if (filter.product !== undefined) {
    const val = String(device.product || '');
    if (filter.product instanceof RegExp) {
      if (!filter.product.test(val)) return false;
    } else if (!val.toLowerCase().includes(String(filter.product).toLowerCase())) {
      return false;
    }
  }

  return true;
}

/**
 * Resolve a profile option (string profile ID or inline profile object).
 *
 * @param {string | object | null | undefined} profileOpt
 * @returns {object | null}
 */
function resolveProfileOption(profileOpt) {
  if (!profileOpt) {
    return null;
  }
  if (typeof profileOpt === 'string') {
    const found = getProfile(profileOpt);
    if (!found) {
      throw new Error(`Unknown HID board profile: "${profileOpt}"`);
    }
    return found;
  }
  if (typeof profileOpt === 'object') {
    return { ...profileOpt };
  }
  throw new TypeError('profile must be a profile ID string or profile object');
}

function yieldImmediate() {
  return new Promise((resolve) => {
    setImmediate(resolve);
  });
}

/**
 * High-level multi-device USB HID wrapper with profile-aware report framing,
 * event-driven continuous reading, async iteration, and serialized request/response.
 */
class HidDevice extends EventEmitter {
  /**
   * @param {object} nativeHandle Underlying `NativeHidDevice` (or mock handle in tests)
   * @param {object} [meta] Device descriptor metadata (path, vendorId, productId, etc.)
   * @param {object | null} [profile] Board profile for report framing defaults
   */
  constructor(nativeHandle, meta = {}, profile = null) {
    super();
    if (!nativeHandle || typeof nativeHandle !== 'object') {
      throw new TypeError('HidDevice requires a native HID handle');
    }
    this._native = nativeHandle;
    this.meta = meta ? { ...meta } : {};
    this.profile = profile ? { ...profile } : matchDeviceToProfile(this.meta);

    this._reading = false;
    this._paused = false;
    this._readLoopToken = 0;
    this._readLoopPromise = null;
    /** @type {Buffer[]} */
    this._pausedBuffer = [];
    this._readOptions = {
      maxLength: 64,
      timeoutMs: 100,
    };
    this._closedEmitted = false;
    this._requestQueue = Promise.resolve();

    // Auto-start continuous reading when the first 'data' listener is attached
    // (unless explicitly paused or already closed/reading).
    this.on('newListener', (eventName) => {
      if (eventName === 'data' && this.isOpen() && !this._paused && !this._reading) {
        this.startReading(this._readOptions);
      }
    });
  }

  /**
   * Open any USB HID device by OS path, VID/PID(/serial), board profile, or filter.
   *
   * @param {string | object} options
   * @param {{ binding?: object }} [context]
   * @returns {HidDevice}
   */
  static open(options, context = {}) {
    const opts = typeof options === 'string' ? { path: options } : options;
    if (!opts || typeof opts !== 'object') {
      throw new TypeError('HidDevice.open requires a path string or options object');
    }

    const nativeBinding = context.binding || require('../main').loadBinding();
    if (!nativeBinding || !nativeBinding.NativeHidDevice) {
      throw new Error('Loaded native binding does not expose NativeHidDevice');
    }

    const profileObj = resolveProfileOption(opts.profile);
    const vendorId = opts.vendorId !== undefined ? opts.vendorId : profileObj?.vendorId;
    const productId = opts.productId !== undefined ? opts.productId : profileObj?.productId;
    const serialNumber = opts.serialNumber;

    // 1. Direct open by OS path
    if (typeof opts.path === 'string' && opts.path.length > 0) {
      const handle = nativeBinding.NativeHidDevice.openByPath(opts.path);
      const meta = {
        path: opts.path,
        ...(vendorId !== undefined ? { vendorId } : {}),
        ...(productId !== undefined ? { productId } : {}),
        ...(serialNumber !== undefined ? { serialNumber } : {}),
      };
      return new HidDevice(handle, meta, profileObj || matchDeviceToProfile(meta));
    }

    const needsEnumeration =
      opts.usagePage !== undefined ||
      opts.usage !== undefined ||
      opts.interfaceNumber !== undefined ||
      opts.manufacturer !== undefined ||
      opts.product !== undefined ||
      (vendorId !== undefined && productId === undefined) ||
      (profileObj !== null && (vendorId === undefined || productId === undefined));

    const filter = {
      ...(vendorId !== undefined ? { vendorId } : {}),
      ...(productId !== undefined ? { productId } : {}),
      ...(serialNumber !== undefined ? { serialNumber } : {}),
      ...(opts.usagePage !== undefined ? { usagePage: opts.usagePage } : {}),
      ...(opts.usage !== undefined ? { usage: opts.usage } : {}),
      ...(opts.interfaceNumber !== undefined ? { interfaceNumber: opts.interfaceNumber } : {}),
      ...(opts.manufacturer !== undefined ? { manufacturer: opts.manufacturer } : {}),
      ...(opts.product !== undefined ? { product: opts.product } : {}),
    };

    // 2. Enumerate & filter when interface/usagePage/partial filter is requested
    if (needsEnumeration) {
      const all = nativeBinding.enumerateDevices(vendorId || 0, productId || 0);
      const matched = all.filter((dev) => matchesDeviceFilter(dev, filter));
      if (matched.length === 0) {
        throw new Error(`No matching USB HID device found for filter: ${JSON.stringify(filter)}`);
      }
      const target = matched[0];
      const handle = nativeBinding.NativeHidDevice.openByPath(target.path);
      return new HidDevice(handle, target, profileObj || matchDeviceToProfile(target));
    }

    // 3. Open by explicit VID + PID (+ optional serial)
    if (vendorId !== undefined && productId !== undefined) {
      let matchedMeta = {
        vendorId,
        productId,
        ...(serialNumber !== undefined ? { serialNumber } : {}),
      };
      if (typeof nativeBinding.enumerateDevices === 'function') {
        try {
          const candidates = nativeBinding
            .enumerateDevices(vendorId, productId)
            .filter((dev) => matchesDeviceFilter(dev, filter));
          if (candidates.length > 0 && candidates[0].path) {
            matchedMeta = candidates[0];
            const handle = nativeBinding.NativeHidDevice.openByPath(candidates[0].path);
            return new HidDevice(handle, matchedMeta, profileObj || matchDeviceToProfile(matchedMeta));
          }
        } catch {
          // Fall back directly to NativeHidDevice.open(vid, pid, serial)
        }
      }

      const handle =
        serialNumber !== undefined
          ? nativeBinding.NativeHidDevice.open(vendorId, productId, serialNumber)
          : nativeBinding.NativeHidDevice.open(vendorId, productId);
      return new HidDevice(handle, matchedMeta, profileObj || matchDeviceToProfile(matchedMeta));
    }

    throw new TypeError(
      'HidDevice.open requires "path", "vendorId"+"productId", a "profile", or device filter fields'
    );
  }

  _ensureOpen() {
    if (!this.isOpen()) {
      throw new Error('HID device is closed');
    }
  }

  isOpen() {
    return Boolean(this._native && this._native.isOpen());
  }

  close() {
    this._reading = false;
    this._paused = false;
    this._pausedBuffer.length = 0;
    this._readLoopToken += 1;

    if (this._native && typeof this._native.close === 'function') {
      this._native.close();
    }

    if (!this._closedEmitted) {
      this._closedEmitted = true;
      this.emit('close');
    }
  }

  getInfo() {
    return this._native.getDeviceInfo();
  }

  /**
   * Read the raw USB HID Report Descriptor bytes from the open device.
   *
   * @returns {Buffer}
   */
  getReportDescriptor() {
    this._ensureOpen();
    if (typeof this._native.getReportDescriptor !== 'function') {
      throw new Error('Underlying native HID handle does not support getReportDescriptor()');
    }
    return this._native.getReportDescriptor();
  }

  write(data) {
    return this._native.write(toBuffer(data));
  }

  writeAsync(data) {
    return this._native.writeAsync(toBuffer(data));
  }

  _buildReportOptions(opts) {
    const profile = this.profile || {};
    return {
      reportId: opts && opts.reportId !== undefined ? opts.reportId : profile.reportId ?? 0,
      reportSize: opts && opts.reportSize !== undefined ? opts.reportSize : profile.reportSize ?? 64,
      pad: opts && opts.pad !== undefined ? opts.pad : profile.padReports ?? true,
    };
  }

  writeReport(payload, opts = {}) {
    const report = formatReport(payload, this._buildReportOptions(opts));
    return this._native.write(report);
  }

  writeReportAsync(payload, opts = {}) {
    const report = formatReport(payload, this._buildReportOptions(opts));
    return this._native.writeAsync(report);
  }

  read(maxLength = 64, timeoutMs = 1000) {
    return this._native.read(maxLength, timeoutMs);
  }

  readAsync(maxLength = 64, timeoutMs = 1000) {
    return this._native.readAsync(maxLength, timeoutMs);
  }

  sendFeatureReport(data) {
    return this._native.sendFeatureReport(toBuffer(data));
  }

  getFeatureReport(reportId, length = 64) {
    return this._native.getFeatureReport(reportId, length);
  }

  setNonBlocking(enabled) {
    this._native.setNonBlocking(Boolean(enabled));
  }

  /**
   * Start event-driven continuous async reading, emitting `'data'` events.
   * Idempotent: calling when already reading updates options without spawning a second loop.
   *
   * @param {{ maxLength?: number, timeoutMs?: number }} [options]
   * @returns {this}
   */
  startReading(options = {}) {
    this._ensureOpen();

    const opts = options || {};
    const maxLength = opts.maxLength !== undefined ? opts.maxLength : this._readOptions.maxLength;
    const timeoutMs = opts.timeoutMs !== undefined ? opts.timeoutMs : this._readOptions.timeoutMs;

    if (!Number.isInteger(maxLength) || maxLength < 1) {
      throw new RangeError('maxLength must be a positive integer');
    }
    if (!Number.isFinite(timeoutMs) || timeoutMs < 0) {
      throw new RangeError('timeoutMs must be a non-negative finite number');
    }

    this._readOptions = { maxLength, timeoutMs };
    this._paused = false;

    if (this._reading) {
      return this;
    }

    this._reading = true;
    const token = ++this._readLoopToken;
    this._launchReadLoop(token);
    return this;
  }

  _launchReadLoop(token) {
    const previousLoop = this._readLoopPromise;

    const loopPromise = (async () => {
      if (previousLoop) {
        try {
          await previousLoop;
        } catch {
          // Ignore errors from any prior stopped loop
        }
      }

      // Yield a microtask so callers attaching via 'newListener' finish registering
      // their callback before any packet is emitted.
      await Promise.resolve();

      // Drain any in-flight packet captured during a pause() before polling again.
      while (
        this._pausedBuffer.length > 0 &&
        this._reading &&
        this._readLoopToken === token &&
        this.isOpen()
      ) {
        const buffered = this._pausedBuffer.shift();
        this.emit('data', buffered);
      }

      while (this._reading && this._readLoopToken === token && this.isOpen()) {
        const { maxLength, timeoutMs } = this._readOptions;
        let raw;
        try {
          raw = await this._native.readAsync(maxLength, timeoutMs);
        } catch (err) {
          if (!this._reading || this._readLoopToken !== token || !this.isOpen()) {
            break;
          }
          this._reading = false;
          if (this.listenerCount('error') > 0) {
            this.emit('error', err);
          }
          break;
        }

        if (!this._reading || this._readLoopToken !== token || !this.isOpen()) {
          // Preserve an already-consumed packet if the loop was paused (not stopped/closed)
          if (this._paused && this.isOpen() && raw && raw.length > 0) {
            this._pausedBuffer.push(Buffer.isBuffer(raw) ? raw : Buffer.from(raw));
          }
          break;
        }

        if (raw && raw.length > 0) {
          const buf = Buffer.isBuffer(raw) ? raw : Buffer.from(raw);
          this.emit('data', buf);
        }

        // Yield to the macrotask queue so timers, stopReading(), and close()
        // are never starved even under synchronous-Promise mock handles.
        if (this._reading && this._readLoopToken === token && this.isOpen()) {
          await yieldImmediate();
        }
      }
    })();

    this._readLoopPromise = loopPromise;
    loopPromise.finally(() => {
      if (this._readLoopPromise === loopPromise) {
        this._readLoopPromise = null;
      }
    });
  }

  /**
   * Stop the continuous background reading loop.
   *
   * @returns {this}
   */
  stopReading() {
    this._reading = false;
    this._readLoopToken += 1;
    if (!this._paused) {
      this._pausedBuffer.length = 0;
    }
    return this;
  }

  /**
   * Pause continuous reading and suppress auto-start on new `'data'` listeners.
   *
   * @returns {this}
   */
  pause() {
    this._paused = true;
    return this.stopReading();
  }

  /**
   * Resume continuous reading after `pause()`.
   *
   * @returns {this}
   */
  resume() {
    this._paused = false;
    if (this.isOpen()) {
      this.startReading(this._readOptions);
    }
    return this;
  }

  /**
   * Whether the continuous reading loop is currently active.
   *
   * @returns {boolean}
   */
  isReading() {
    return Boolean(this._reading && this.isOpen());
  }

  /**
   * Async iterable interface enabling `for await (const report of dev) { ... }`.
   *
   * @returns {AsyncIterableIterator<Buffer>}
   */
  [Symbol.asyncIterator]() {
    /** @type {Buffer[]} */
    const queue = [];
    /** @type {Array<{ resolve: (res: IteratorResult<Buffer>) => void, reject: (err: any) => void }>} */
    const waiters = [];
    let ended = !this.isOpen();
    let pendingError = null;
    let cleanedUp = false;

    const wasReadingBefore = this.isReading();

    const cleanup = () => {
      if (cleanedUp) {
        return;
      }
      cleanedUp = true;
      this.off('data', onData);
      this.off('close', onClose);
      this.off('error', onError);
      if (!wasReadingBefore && this.listenerCount('data') === 0 && this.isReading()) {
        this.stopReading();
      }
    };

    const onData = (buf) => {
      if (ended) {
        return;
      }
      if (waiters.length > 0) {
        const waiter = waiters.shift();
        waiter.resolve({ value: buf, done: false });
      } else {
        queue.push(buf);
      }
    };

    const onClose = () => {
      ended = true;
      cleanup();
      while (waiters.length > 0) {
        const waiter = waiters.shift();
        waiter.resolve({ value: undefined, done: true });
      }
    };

    const onError = (err) => {
      ended = true;
      cleanup();
      if (waiters.length > 0) {
        const waiter = waiters.shift();
        waiter.reject(err);
        while (waiters.length > 0) {
          waiters.shift().resolve({ value: undefined, done: true });
        }
      } else {
        pendingError = err;
      }
    };

    if (!ended) {
      this.on('data', onData);
      this.once('close', onClose);
      this.once('error', onError);
      if (!this.isReading() && this.isOpen()) {
        this.startReading(this._readOptions);
      }
    }

    const iterator = {
      [Symbol.asyncIterator]() {
        return this;
      },
      next() {
        if (queue.length > 0) {
          return Promise.resolve({ value: queue.shift(), done: false });
        }
        if (pendingError !== null) {
          const err = pendingError;
          pendingError = null;
          return Promise.reject(err);
        }
        if (ended) {
          return Promise.resolve({ value: undefined, done: true });
        }
        return new Promise((resolve, reject) => {
          waiters.push({ resolve, reject });
        });
      },
      return() {
        ended = true;
        queue.length = 0;
        cleanup();
        while (waiters.length > 0) {
          waiters.shift().resolve({ value: undefined, done: true });
        }
        return Promise.resolve({ value: undefined, done: true });
      },
      throw(err) {
        ended = true;
        queue.length = 0;
        cleanup();
        while (waiters.length > 0) {
          waiters.shift().reject(err);
        }
        return Promise.reject(err);
      },
    };

    return iterator;
  }

  /**
   * Perform a serialized write-then-read request/response transaction.
   * Concurrent calls are strictly queued FIFO so writes and reads never interleave.
   *
   * @param {Buffer | Uint8Array | number[] | string} payload
   * @param {{
   *   timeoutMs?: number,
   *   maxLength?: number,
   *   match?: (report: Buffer) => boolean,
   *   reportId?: number | null | false,
   *   reportSize?: number,
   *   pad?: boolean,
   *   raw?: boolean,
   * }} [options]
   * @returns {Promise<Buffer>}
   */
  request(payload, options = {}) {
    const run = () => this._executeRequest(payload, options);
    const resultPromise = this._requestQueue.then(run, run);
    // Keep queue alive regardless of whether this individual request rejects
    this._requestQueue = resultPromise.then(
      () => undefined,
      () => undefined
    );
    return resultPromise;
  }

  async _executeRequest(payload, options = {}) {
    this._ensureOpen();

    const opts = options || {};
    const timeoutMs = opts.timeoutMs !== undefined ? opts.timeoutMs : 1000;
    const maxLength =
      opts.maxLength !== undefined
        ? opts.maxLength
        : this._readOptions.maxLength || 64;
    const match = typeof opts.match === 'function' ? opts.match : null;
    const raw = Boolean(opts.raw);

    if (!Number.isFinite(timeoutMs) || timeoutMs <= 0) {
      throw new RangeError('timeoutMs must be a positive finite number');
    }

    const writePromiseFactory = () => {
      if (raw) {
        return this.writeAsync(payload);
      }
      return this.writeReportAsync(payload, {
        reportId: opts.reportId,
        reportSize: opts.reportSize,
        pad: opts.pad,
      });
    };

    // If the continuous read loop is active, intercept matching 'data' packets
    // without issuing a conflicting concurrent native readAsync().
    if (this.isReading()) {
      return new Promise((resolve, reject) => {
        let settled = false;
        let timer = null;

        const finish = (err, value) => {
          if (settled) {
            return;
          }
          settled = true;
          if (timer !== null) {
            clearTimeout(timer);
            timer = null;
          }
          this.off('data', onData);
          this.off('close', onClose);
          this.off('error', onError);
          if (err) {
            reject(err);
          } else {
            resolve(value);
          }
        };

        const onData = (buf) => {
          let matched = true;
          if (match) {
            try {
              matched = Boolean(match(buf));
            } catch (err) {
              finish(err);
              return;
            }
          }
          if (matched) {
            finish(null, buf);
          }
        };

        const onClose = () => {
          finish(new Error('HID device closed while waiting for request response'));
        };

        const onError = (err) => {
          finish(err);
        };

        // Register listeners BEFORE writing so fast responses are never missed.
        this.on('data', onData);
        this.once('close', onClose);
        this.once('error', onError);

        timer = setTimeout(() => {
          finish(new Error(`HID request timed out after ${timeoutMs}ms`));
        }, timeoutMs);

        Promise.resolve()
          .then(writePromiseFactory)
          .catch((err) => {
            finish(err);
          });
      });
    }

    // Otherwise, perform write then bounded readAsync() polling until matched or timed out.
    await writePromiseFactory();

    const deadline = Date.now() + timeoutMs;
    while (this.isOpen()) {
      const remaining = deadline - Date.now();
      if (remaining <= 0) {
        throw new Error(`HID request timed out after ${timeoutMs}ms`);
      }

      const rawBuf = await this.readAsync(maxLength, Math.max(1, remaining));
      if (!this.isOpen()) {
        throw new Error('HID device closed while waiting for request response');
      }

      if (rawBuf && rawBuf.length > 0) {
        const buf = Buffer.isBuffer(rawBuf) ? rawBuf : Buffer.from(rawBuf);
        if (!match || match(buf)) {
          return buf;
        }
      } else {
        // Guard against tight synchronous-Promise mocks returning empty buffers.
        await yieldImmediate();
      }
    }

    throw new Error('HID device closed while waiting for request response');
  }
}

if (typeof Symbol.dispose === 'symbol') {
  HidDevice.prototype[Symbol.dispose] = function dispose() {
    this.close();
  };
}

module.exports = {
  HidDevice,
  matchesDeviceFilter,
  resolveProfileOption,
};
