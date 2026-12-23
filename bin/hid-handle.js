#!/usr/bin/env node
'use strict';

const pkg = require('../package.json');
const {
  enumerateDevices,
  openDevice,
  DeviceMonitor,
  BUILT_IN_PROFILES,
  matchDeviceToProfile,
} = require('../main');

function formatHex(num, width = 4) {
  if (typeof num !== 'number' || !Number.isFinite(num)) {
    return '-'.repeat(width);
  }
  return `0x${(num >>> 0).toString(16).padStart(width, '0')}`;
}

function parseIntArg(raw, flagName) {
  if (typeof raw !== 'string' || !raw.trim()) {
    throw new Error(`Missing integer value for ${flagName}`);
  }
  const s = raw.trim();
  let val;
  if (/^0[xX][0-9a-fA-F]+$/.test(s)) {
    val = parseInt(s.slice(2), 16);
  } else if (/^\d+$/.test(s)) {
    val = parseInt(s, 10);
  } else {
    throw new Error(`Invalid integer value "${raw}" for ${flagName} (use decimal or 0xHEX)`);
  }
  if (!Number.isSafeInteger(val) || val < 0) {
    throw new Error(`Out-of-range integer value "${raw}" for ${flagName}`);
  }
  return val;
}

function parseHexBytes(raw) {
  if (typeof raw !== 'string' || !raw.trim()) {
    throw new Error('--send requires a non-empty hex byte string (e.g. "01 02 03")');
  }
  const tokens = raw
    .trim()
    .split(/[\s,]+/)
    .filter(Boolean);

  // Support compact even-length hex string like "010203" or "0x010203"
  if (tokens.length === 1) {
    const clean = tokens[0].replace(/^0[xX]/, '');
    if (/^[0-9a-fA-F]+$/.test(clean) && clean.length >= 2 && clean.length % 2 === 0) {
      return Buffer.from(clean, 'hex');
    }
  }

  const bytes = [];
  for (const tok of tokens) {
    const clean = tok.replace(/^0[xX]/, '');
    if (!/^[0-9a-fA-F]{1,2}$/.test(clean)) {
      throw new Error(`Invalid hex byte "${tok}" in --send`);
    }
    bytes.push(parseInt(clean, 16));
  }
  return Buffer.from(bytes);
}

function formatTable(headers, rows) {
  const widths = headers.map((h, i) => {
    let max = String(h).length;
    for (const row of rows) {
      const cell = row[i] === undefined || row[i] === null ? '' : String(row[i]);
      if (cell.length > max) max = cell.length;
    }
    return max;
  });

  const renderRow = (cells) =>
    cells
      .map((cell, i) => String(cell ?? '').padEnd(widths[i]))
      .join('  ')
      .trimEnd();

  const lines = [
    renderRow(headers),
    widths.map((w) => '-'.repeat(w)).join('  '),
  ];
  for (const row of rows) {
    lines.push(renderRow(row));
  }
  return lines.join('\n');
}

function formatHexDump(buf) {
  const lines = [];
  for (let offset = 0; offset < buf.length; offset += 16) {
    const slice = buf.subarray(offset, Math.min(offset + 16, buf.length));
    const hexPart = Array.from(slice, (b) => b.toString(16).padStart(2, '0'))
      .join(' ')
      .padEnd(16 * 3 - 1, ' ');
    const asciiPart = Array.from(slice, (b) => (b >= 0x20 && b <= 0x7e ? String.fromCharCode(b) : '.')).join('');
    lines.push(`${offset.toString(16).padStart(4, '0')}  ${hexPart}  |${asciiPart}|`);
  }
  return lines.join('\n');
}

function printHelp(stream = process.stdout) {
  stream.write(
    [
      `hid-handle v${pkg.version} — Universal USB HID discovery, monitoring & probing CLI`,
      '',
      'Usage:',
      '  hid-handle list [--vid 0x....] [--pid 0x....] [--profile <id>] [--json]',
      '  hid-handle profiles [--json]',
      '  hid-handle watch [--vid 0x....] [--pid 0x....] [--profile <id>] [--interval 500] [--json]',
      '  hid-handle probe (<path> | --vid 0x.... --pid 0x.... [--serial <sn>])',
      '                   [--profile <id>] [--descriptor] [--send "01 02 03"]',
      '                   [--read] [--raw] [--timeout 1000] [--report-size 64] [--json]',
      '  hid-handle --version | -v',
      '  hid-handle --help | -h',
      '',
    ].join('\n')
  );
}

const VALUE_FLAGS = new Set([
  '--vid',
  '--pid',
  '--profile',
  '--interval',
  '--serial',
  '--send',
  '--timeout',
  '--report-size',
]);

const BOOL_FLAGS = new Set([
  '--json',
  '--descriptor',
  '--read',
  '--raw',
  '--help',
  '-h',
  '--version',
  '-v',
]);

function parseArgs(argv) {
  const positionals = [];
  const flags = {};

  for (let i = 0; i < argv.length; i++) {
    const arg = argv[i];
    if (arg === '--') {
      positionals.push(...argv.slice(i + 1));
      break;
    }

    if (arg.startsWith('-')) {
      const eqIdx = arg.indexOf('=');
      let key = arg;
      let inlineVal;
      if (eqIdx !== -1) {
        key = arg.slice(0, eqIdx);
        inlineVal = arg.slice(eqIdx + 1);
      }

      if (BOOL_FLAGS.has(key)) {
        if (inlineVal !== undefined) {
          throw new Error(`Flag ${key} does not take a value`);
        }
        flags[key] = true;
        continue;
      }

      if (VALUE_FLAGS.has(key)) {
        let val = inlineVal;
        if (val === undefined) {
          if (i + 1 >= argv.length) {
            throw new Error(`Missing value for flag ${key}`);
          }
          val = argv[++i];
        }
        flags[key] = val;
        continue;
      }

      throw new Error(`Unknown option: ${arg}`);
    }

    positionals.push(arg);
  }

  return { positionals, flags };
}

function buildFilterFromFlags(flags) {
  const filter = {};
  if (flags['--vid'] !== undefined) {
    filter.vendorId = parseIntArg(flags['--vid'], '--vid');
  }
  if (flags['--pid'] !== undefined) {
    filter.productId = parseIntArg(flags['--pid'], '--pid');
  }
  if (flags['--profile'] !== undefined) {
    filter.profile = flags['--profile'];
  }
  return Object.keys(filter).length > 0 ? filter : undefined;
}

function cmdProfiles(flags, stdout) {
  const profiles = Object.values(BUILT_IN_PROFILES);
  if (flags['--json']) {
    stdout.write(`${JSON.stringify(profiles, null, 2)}\n`);
    return 0;
  }

  const rows = profiles.map((p) => [
    p.id,
    p.name,
    p.vendorId !== undefined
      ? `${formatHex(p.vendorId)}:${p.productId !== undefined ? formatHex(p.productId) : '****'}`
      : 'any',
    String(p.reportSize),
    p.reportId === null || p.reportId === false ? 'none' : String(p.reportId),
    p.padReports ? 'yes' : 'no',
  ]);
  stdout.write(`${formatTable(['ID', 'Name', 'VID:PID', 'ReportSize', 'ReportID', 'Pad'], rows)}\n`);
  return 0;
}

function cmdList(flags, stdout) {
  const filter = buildFilterFromFlags(flags);
  const devices = enumerateDevices(filter);
  const enriched = devices.map((dev) => ({
    ...dev,
    profile: matchDeviceToProfile(dev).id,
  }));

  if (flags['--json']) {
    stdout.write(`${JSON.stringify(enriched, null, 2)}\n`);
    return 0;
  }

  if (enriched.length === 0) {
    stdout.write('No matching USB HID devices found.\n');
    return 0;
  }

  const rows = enriched.map((d) => [
    `${formatHex(d.vendorId)}:${formatHex(d.productId)}`,
    String(d.interfaceNumber ?? -1),
    `${formatHex(d.usagePage)}:${formatHex(d.usage)}`,
    d.product || d.manufacturer || '(unnamed)',
    d.profile,
    d.path || '',
  ]);
  stdout.write(
    `${formatTable(['VID:PID', 'IF', 'UsagePage:Usage', 'Product', 'Profile', 'Path'], rows)}\n`
  );
  return 0;
}

function cmdWatch(flags, stdout) {
  const filter = buildFilterFromFlags(flags);
  const intervalMs = flags['--interval'] !== undefined
    ? parseIntArg(flags['--interval'], '--interval')
    : 500;
  const asJson = Boolean(flags['--json']);

  const monitor = new DeviceMonitor({
    filter: filter || null,
    intervalMs,
    unref: false,
  });

  const emitEvent = (type, dev) => {
    const profile = matchDeviceToProfile(dev).id;
    if (asJson) {
      stdout.write(
        `${JSON.stringify({
          event: type,
          timestamp: new Date().toISOString(),
          profile,
          device: dev,
        })}\n`
      );
    } else {
      const tag = type === 'attach' ? '[ATTACH]' : '[DETACH]';
      const vidPid = `${formatHex(dev.vendorId)}:${formatHex(dev.productId)}`;
      const name = dev.product || dev.manufacturer || '(unnamed)';
      stdout.write(`${tag} ${vidPid}  ${name}  profile=${profile}  path=${dev.path || ''}\n`);
    }
  };

  monitor.on('attach', (dev) => emitEvent('attach', dev));
  monitor.on('detach', (dev) => emitEvent('detach', dev));
  monitor.on('error', (err) => {
    process.stderr.write(`Monitor error: ${err.message}\n`);
  });

  monitor.start();
  if (!asJson) {
    stdout.write(`Watching USB HID devices (interval=${intervalMs}ms). Press Ctrl+C to stop.\n`);
  }

  return new Promise((resolve) => {
    const stop = () => {
      monitor.stop();
      process.off('SIGINT', stop);
      process.off('SIGTERM', stop);
      resolve(0);
    };
    process.on('SIGINT', stop);
    process.on('SIGTERM', stop);
  });
}

function cmdProbe(positionals, flags, stdout) {
  const targetPath = positionals[0];
  const hasVid = flags['--vid'] !== undefined;
  const hasPid = flags['--pid'] !== undefined;

  if (!targetPath && !(hasVid && hasPid)) {
    throw new Error('probe requires a <path> argument or both --vid and --pid');
  }

  const openOpts = {};
  if (targetPath) {
    openOpts.path = targetPath;
  }
  if (hasVid) {
    openOpts.vendorId = parseIntArg(flags['--vid'], '--vid');
  }
  if (hasPid) {
    openOpts.productId = parseIntArg(flags['--pid'], '--pid');
  }
  if (flags['--serial'] !== undefined) {
    openOpts.serialNumber = flags['--serial'];
  }
  if (flags['--profile'] !== undefined) {
    openOpts.profile = flags['--profile'];
  }

  const timeoutMs = flags['--timeout'] !== undefined
    ? parseIntArg(flags['--timeout'], '--timeout')
    : 1000;
  const reportSize = flags['--report-size'] !== undefined
    ? parseIntArg(flags['--report-size'], '--report-size')
    : 64;
  const sendBytes = flags['--send'] !== undefined ? parseHexBytes(flags['--send']) : null;
  const rawMode = Boolean(flags['--raw']);
  const asJson = Boolean(flags['--json']);

  const dev = openDevice(openOpts);
  try {
    const info = dev.getInfo();
    const result = {
      meta: dev.meta,
      info,
      profile: dev.profile ? dev.profile.id : 'generic',
    };

    if (flags['--descriptor']) {
      const desc = dev.getReportDescriptor();
      result.descriptorLength = desc.length;
      result.descriptorHex = desc.toString('hex');
      if (!asJson) {
        result._descriptorBuf = desc;
      }
    }

    if (sendBytes) {
      const bytesWritten = rawMode
        ? dev.write(sendBytes)
        : dev.writeReport(sendBytes, { reportSize });
      result.sentHex = sendBytes.toString('hex');
      result.bytesWritten = bytesWritten;
    }

    if (flags['--read']) {
      const received = dev.read(reportSize, timeoutMs);
      result.receivedLength = received.length;
      result.receivedHex = received.toString('hex');
      if (!asJson) {
        result._receivedBuf = received;
      }
    }

    if (asJson) {
      stdout.write(`${JSON.stringify(result, null, 2)}\n`);
      return 0;
    }

    stdout.write(`Profile:      ${result.profile}\n`);
    if (dev.meta.path) {
      stdout.write(`Path:         ${dev.meta.path}\n`);
    }
    if (dev.meta.vendorId !== undefined || dev.meta.productId !== undefined) {
      stdout.write(`VID:PID:      ${formatHex(dev.meta.vendorId)}:${formatHex(dev.meta.productId)}\n`);
    }
    stdout.write(`Manufacturer: ${info.manufacturer || ''}\n`);
    stdout.write(`Product:      ${info.product || ''}\n`);
    stdout.write(`Serial:       ${info.serialNumber || ''}\n`);

    if (result._descriptorBuf) {
      stdout.write(`\nReport Descriptor (${result._descriptorBuf.length} bytes):\n`);
      stdout.write(`${formatHexDump(result._descriptorBuf)}\n`);
    }
    if (sendBytes) {
      stdout.write(`\nSent ${result.bytesWritten} bytes (${rawMode ? 'raw' : `reportSize=${reportSize}`}): ${result.sentHex}\n`);
    }
    if (result._receivedBuf) {
      stdout.write(`\nReceived (${result._receivedBuf.length} bytes):\n`);
      if (result._receivedBuf.length > 0) {
        stdout.write(`${formatHexDump(result._receivedBuf)}\n`);
      } else {
        stdout.write('(timeout / 0 bytes)\n');
      }
    }

    return 0;
  } finally {
    dev.close();
  }
}

async function runCli(argv, io = { stdout: process.stdout, stderr: process.stderr }) {
  const stdout = io.stdout || process.stdout;
  const stderr = io.stderr || process.stderr;

  let parsed;
  try {
    parsed = parseArgs(argv);
  } catch (err) {
    stderr.write(`Error: ${err.message}\n`);
    return 1;
  }

  const { positionals, flags } = parsed;

  if (flags['--version'] || flags['-v']) {
    stdout.write(`${pkg.version}\n`);
    return 0;
  }

  const cmd = positionals[0];
  if (!cmd || cmd === 'help' || flags['--help'] || flags['-h']) {
    printHelp(stdout);
    return 0;
  }

  try {
    switch (cmd) {
      case 'profiles':
        return cmdProfiles(flags, stdout);
      case 'list':
        return cmdList(flags, stdout);
      case 'watch':
        return await cmdWatch(flags, stdout);
      case 'probe':
        return cmdProbe(positionals.slice(1), flags, stdout);
      default:
        stderr.write(`Error: Unknown command "${cmd}". Run "hid-handle --help" for usage.\n`);
        return 1;
    }
  } catch (err) {
    stderr.write(`Error: ${err && err.message ? err.message : String(err)}\n`);
    return 1;
  }
}

if (require.main === module) {
  runCli(process.argv.slice(2)).then((code) => {
    process.exitCode = code;
  });
}

module.exports = {
  runCli,
  parseArgs,
  parseIntArg,
  parseHexBytes,
  formatTable,
  formatHexDump,
};
