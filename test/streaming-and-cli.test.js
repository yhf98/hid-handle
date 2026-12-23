'use strict';

const test = require('node:test');
const assert = require('node:assert/strict');
const path = require('node:path');
const { execFileSync } = require('node:child_process');

const pkg = require('../package.json');
const { HidDevice } = require('../lib/hid-device');
const { BUILT_IN_PROFILES } = require('../lib/profiles');
const { parseHexBytes, parseIntArg, formatHexDump } = require('../bin/hid-handle');

const CLI_PATH = path.resolve(__dirname, '..', 'bin', 'hid-handle.js');

/**
 * Create a programmable async mock native HID handle for streaming & request tests.
 */
function createStreamMockHandle(options = {}) {
  let open = true;
  const writes = [];
  const incomingQueue = [];
  const pendingReads = [];
  let descriptorBuf = options.descriptor !== undefined
    ? options.descriptor
    : Buffer.from([0x05, 0x01, 0x09, 0x06, 0xa1, 0x01, 0xc0]);
  let failNextRead = null;
  let onWrite = options.onWrite || null;

  function pushIncoming(buf) {
    const packet = Buffer.isBuffer(buf) ? buf : Buffer.from(buf);
    if (pendingReads.length > 0) {
      const waiter = pendingReads.shift();
      clearTimeout(waiter.timer);
      waiter.resolve(packet);
    } else {
      incomingQueue.push(packet);
    }
  }

  function triggerReadError(err) {
    if (pendingReads.length > 0) {
      const waiter = pendingReads.shift();
      clearTimeout(waiter.timer);
      waiter.reject(err);
    } else {
      failNextRead = err;
    }
  }

  const handle = {
    writes,
    pushIncoming,
    triggerReadError,
    setOnWrite(fn) {
      onWrite = fn;
    },
    isOpen() {
      return open;
    },
    close() {
      open = false;
      while (pendingReads.length > 0) {
        const waiter = pendingReads.shift();
        clearTimeout(waiter.timer);
        waiter.resolve(Buffer.alloc(0));
      }
    },
    write(buf) {
      if (!open) throw new Error('HID device is closed');
      const copy = Buffer.from(buf);
      writes.push(copy);
      if (onWrite) onWrite(copy, pushIncoming);
      return copy.length;
    },
    async writeAsync(buf) {
      return this.write(buf);
    },
    read() {
      if (!open) throw new Error('HID device is closed');
      return incomingQueue.length > 0 ? incomingQueue.shift() : Buffer.alloc(0);
    },
    readAsync(maxLength = 64, timeoutMs = 100) {
      if (!open) {
        return Promise.reject(new Error('HID device is closed'));
      }
      if (failNextRead) {
        const err = failNextRead;
        failNextRead = null;
        return Promise.reject(err);
      }
      if (incomingQueue.length > 0) {
        const pkt = incomingQueue.shift();
        return Promise.resolve(pkt.subarray(0, maxLength));
      }
      return new Promise((resolve, reject) => {
        const timer = setTimeout(() => {
          const idx = pendingReads.indexOf(entry);
          if (idx !== -1) pendingReads.splice(idx, 1);
          resolve(Buffer.alloc(0));
        }, Math.min(timeoutMs, 30));
        const entry = { resolve, reject, timer };
        pendingReads.push(entry);
      });
    },
    getDeviceInfo() {
      return { manufacturer: 'MockCorp', product: 'MockStreamBoard', serialNumber: 'S-123' };
    },
    setNonBlocking() {},
    sendFeatureReport(buf) {
      return buf.length;
    },
    getFeatureReport(id, len = 8) {
      const b = Buffer.alloc(len);
      b[0] = id & 0xff;
      return b;
    },
  };

  if (options.omitDescriptor !== true) {
    handle.getReportDescriptor = function getReportDescriptor() {
      if (!open) throw new Error('HID device is closed');
      return Buffer.from(descriptorBuf);
    };
  }

  return handle;
}

function runCliSubprocess(args) {
  return execFileSync(process.execPath, [CLI_PATH, ...args], {
    encoding: 'utf8',
    timeout: 15000,
  });
}

test('HidDevice getReportDescriptor() returns descriptor and guards closed/unsupported handles', () => {
  const mock = createStreamMockHandle({ descriptor: Buffer.from([0x06, 0x00, 0xff, 0x09, 0x01]) });
  const dev = new HidDevice(mock, { vendorId: 0x0483, productId: 0x5750 });

  const desc = dev.getReportDescriptor();
  assert.ok(Buffer.isBuffer(desc));
  assert.deepEqual(desc, Buffer.from([0x06, 0x00, 0xff, 0x09, 0x01]));

  dev.close();
  assert.throws(() => dev.getReportDescriptor(), /closed/i);

  const mockNoDesc = createStreamMockHandle({ omitDescriptor: true });
  const devNoDesc = new HidDevice(mockNoDesc);
  assert.throws(() => devNoDesc.getReportDescriptor(), /getReportDescriptor/);
  devNoDesc.close();
});

test('HidDevice auto-starts on data listener, supports pause/resume/stopReading, and emits error/close', async () => {
  const mock = createStreamMockHandle();
  const dev = new HidDevice(mock);
  let closeCount = 0;

  try {
    assert.equal(dev.isReading(), false);

    const received = [];
    dev.on('close', () => {
      closeCount += 1;
    });

    // Attaching 'data' listener auto-starts reading
    dev.on('data', (buf) => {
      received.push(Buffer.from(buf));
    });
    assert.equal(dev.isReading(), true);

    // Calling startReading() again is idempotent
    assert.equal(dev.startReading({ maxLength: 64, timeoutMs: 25 }), dev);
    assert.equal(dev.isReading(), true);

    mock.pushIncoming([0x01, 0xaa]);
    mock.pushIncoming([0x02, 0xbb]);

    await new Promise((resolve) => setTimeout(resolve, 40));
    assert.equal(received.length, 2);
    assert.deepEqual(received[0], Buffer.from([0x01, 0xaa]));
    assert.deepEqual(received[1], Buffer.from([0x02, 0xbb]));

    // Pause stops loop and prevents auto-start on additional listeners
    dev.pause();
    assert.equal(dev.isReading(), false);
    dev.on('data', () => {});
    assert.equal(dev.isReading(), false);

    mock.pushIncoming([0x03, 0xcc]);
    await new Promise((resolve) => setTimeout(resolve, 30));
    assert.equal(received.length, 2);

    // Resume restarts reading and receives the packet without loss
    dev.resume();
    assert.equal(dev.isReading(), true);
    await new Promise((resolve) => setTimeout(resolve, 40));
    assert.equal(received.length, 3);
    assert.deepEqual(received[2], Buffer.from([0x03, 0xcc]));

    // Read error emits 'error' and stops loop
    const errors = [];
    dev.on('error', (err) => errors.push(err));
    mock.triggerReadError(new Error('USB stall'));
    await new Promise((resolve) => setTimeout(resolve, 30));
    assert.equal(errors.length, 1);
    assert.match(errors[0].message, /USB stall/);
    assert.equal(dev.isReading(), false);
  } finally {
    // close() emits 'close' exactly once
    dev.close();
    dev.close();
  }
  assert.equal(closeCount, 1);
  assert.equal(dev.isOpen(), false);
});

test('HidDevice Symbol.asyncIterator yields packets, cleans up on break, and exits on close', async () => {
  const mock = createStreamMockHandle();
  const dev = new HidDevice(mock);

  mock.pushIncoming([0x10, 0x01]);
  mock.pushIncoming([0x10, 0x02]);
  mock.pushIncoming([0x10, 0x03]);

  const seen = [];
  for await (const pkt of dev) {
    seen.push(pkt[1]);
    if (seen.length === 2) {
      break;
    }
  }
  assert.deepEqual(seen, [0x01, 0x02]);
  // Iterator started reading itself and should clean up its listener & stop reading on break
  assert.equal(dev.listenerCount('data'), 0);
  assert.equal(dev.isReading(), false);

  // Second iterator drains remaining packet then exits cleanly on close()
  const rest = [];
  const iterDone = (async () => {
    for await (const pkt of dev) {
      rest.push(pkt[1]);
    }
  })();

  setTimeout(() => {
    mock.pushIncoming([0x10, 0x04]);
  }, 15);
  setTimeout(() => {
    dev.close();
  }, 50);

  await iterDone;
  assert.deepEqual(rest, [0x03, 0x04]);
});

test('HidDevice.request() serializes concurrent calls FIFO, honors match predicate, and handles timeouts (polling mode)', async () => {
  const order = [];
  const mock = createStreamMockHandle({
    onWrite(written, pushIncoming) {
      // stm32-hid profile prepends reportId 0, so command byte is at index 1
      const cmd = written[1];
      order.push(`write:${cmd}`);
      // First push an unrelated noise packet, then push matching response after a short delay
      setTimeout(() => {
        pushIncoming(Buffer.from([0xff, 0x00])); // noise frame (should be skipped by match)
        pushIncoming(Buffer.from([0x80, cmd, 0x42]));
      }, cmd === 0x01 ? 25 : 5);
    },
  });

  const dev = new HidDevice(mock, { vendorId: 0x0483, productId: 0x5750 });
  assert.equal(dev.isReading(), false);

  const [res1, res2] = await Promise.all([
    dev.request([0x01], {
      timeoutMs: 500,
      match: (buf) => buf[0] === 0x80 && buf[1] === 0x01,
    }),
    dev.request([0x02], {
      timeoutMs: 500,
      match: (buf) => buf[0] === 0x80 && buf[1] === 0x02,
    }),
  ]);

  assert.deepEqual(res1, Buffer.from([0x80, 0x01, 0x42]));
  assert.deepEqual(res2, Buffer.from([0x80, 0x02, 0x42]));
  // Strict FIFO: write:2 cannot occur before request 1 completes
  assert.deepEqual(order, ['write:1', 'write:2']);

  // Timeout rejection when no matching packet arrives
  mock.setOnWrite(null);
  await assert.rejects(
    () => dev.request([0x99], { timeoutMs: 60, raw: true }),
    /timed out/i
  );

  dev.close();
  await assert.rejects(() => dev.request([0x01]), /closed/i);
});

test('HidDevice.request() works seamlessly while continuous reading loop is active (isReading() === true)', async () => {
  const writeSeq = [];
  const mock = createStreamMockHandle({
    onWrite(written, pushIncoming) {
      const tag = written[0]; // raw: true -> first byte is tag
      writeSeq.push(tag);
      setTimeout(() => {
        pushIncoming(Buffer.from([0xee, 0x00])); // non-matching telemetry packet
        pushIncoming(Buffer.from([0xaa, tag]));
      }, tag === 0x11 ? 25 : 5);
    },
  });

  const dev = new HidDevice(mock);
  const allData = [];
  dev.on('data', (buf) => allData.push(buf));
  assert.equal(dev.isReading(), true);

  const [r1, r2] = await Promise.all([
    dev.request([0x11], { raw: true, timeoutMs: 500, match: (b) => b[0] === 0xaa && b[1] === 0x11 }),
    dev.request([0x22], { raw: true, timeoutMs: 500, match: (b) => b[0] === 0xaa && b[1] === 0x22 }),
  ]);

  assert.deepEqual(r1, Buffer.from([0xaa, 0x11]));
  assert.deepEqual(r2, Buffer.from([0xaa, 0x22]));
  assert.deepEqual(writeSeq, [0x11, 0x22]);
  assert.ok(allData.length >= 4);

  // Timeout while reading loop is active
  mock.setOnWrite(null);
  await assert.rejects(
    () => dev.request([0x33], { raw: true, timeoutMs: 60, match: (b) => b[0] === 0x77 }),
    /timed out/i
  );

  dev.close();
});

test('CLI helper parsers and formatters work cleanly', () => {
  assert.equal(parseIntArg('0x0483', '--vid'), 0x0483);
  assert.equal(parseIntArg('64', '--report-size'), 64);
  assert.throws(() => parseIntArg('xyz', '--vid'), /Invalid integer/);

  assert.deepEqual(parseHexBytes('01 02 03'), Buffer.from([1, 2, 3]));
  assert.deepEqual(parseHexBytes('0x0a,0x0b'), Buffer.from([0x0a, 0x0b]));
  assert.deepEqual(parseHexBytes('deadbeef'), Buffer.from([0xde, 0xad, 0xbe, 0xef]));
  assert.throws(() => parseHexBytes('zz'), /Invalid hex byte/);

  const dump = formatHexDump(Buffer.from('Hi\x00!'));
  assert.match(dump, /^0000\s+48 69 00 21.*\|Hi\.!\|$/);
});

test('CLI --version, --help, profiles --json, list --json, and bad-arg exit codes', () => {
  const versionOut = runCliSubprocess(['--version']).trim();
  assert.equal(versionOut, pkg.version);

  const helpOut = runCliSubprocess(['--help']);
  assert.match(helpOut, /hid-handle/);
  assert.match(helpOut, /list/);
  assert.match(helpOut, /profiles/);
  assert.match(helpOut, /watch/);
  assert.match(helpOut, /probe/);

  const profilesOut = runCliSubprocess(['profiles', '--json']);
  const profiles = JSON.parse(profilesOut);
  assert.ok(Array.isArray(profiles));
  for (const id of Object.keys(BUILT_IN_PROFILES)) {
    assert.ok(profiles.some((p) => p.id === id), `CLI profiles missing ${id}`);
  }

  // Live host enumeration via CLI
  const listOut = runCliSubprocess(['list', '--json']);
  const devices = JSON.parse(listOut);
  assert.ok(Array.isArray(devices));
  for (const d of devices) {
    assert.equal(typeof d.path, 'string');
    assert.equal(typeof d.vendorId, 'number');
    assert.equal(typeof d.productId, 'number');
    assert.equal(typeof d.profile, 'string');
  }

  // Bad command -> non-zero exit code
  assert.throws(
    () => runCliSubprocess(['nonexistent-subcommand']),
    (err) => err.status !== 0 && /Unknown command/i.test(err.stderr)
  );

  // Invalid flag value -> non-zero exit code
  assert.throws(
    () => runCliSubprocess(['list', '--vid', 'not-a-hex']),
    (err) => err.status !== 0 && /Invalid integer/i.test(err.stderr)
  );

  // Probe missing path and vid/pid -> non-zero exit code
  assert.throws(
    () => runCliSubprocess(['probe']),
    (err) => err.status !== 0 && /probe requires/i.test(err.stderr)
  );
});
