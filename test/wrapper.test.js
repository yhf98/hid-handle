'use strict';

const test = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');

const api = require('../main');
const pkg = require('../package.json');

const ROOT = path.resolve(__dirname, '..');

test('main.js exports clean API without legacy dead exports', () => {
  assert.equal(typeof api.HidHandle, 'function');
  assert.equal(typeof api.loadBinding, 'function');
  assert.equal(typeof api.getBinding, 'function');
  assert.equal(typeof api.initHidHandle, 'function');
  assert.equal('setDriverType' in api, false);
});

test('loadBinding, getBinding, and HidHandle return the same cached instance', async () => {
  const b1 = api.loadBinding();
  const b2 = api.getBinding();
  const p = api.HidHandle();

  assert.ok(p instanceof Promise);
  const b3 = await p;

  assert.strictEqual(b1, b2);
  assert.strictEqual(b1, b3);
});

test('initHidHandle helper works with default and custom VID/PID', () => {
  const r1 = api.initHidHandle();
  assert.equal(typeof r1, 'number');

  const r2 = api.initHidHandle(0x0000, 0x0000);
  assert.equal(typeof r2, 'number');
  assert.notEqual(r2, 0);
});

test('package.json metadata and TypeScript declarations are consistent', () => {
  assert.equal(pkg.main, 'main.js');
  assert.equal(pkg.types, 'index.d.ts');
  assert.equal(pkg.license, 'MIT');
  assert.equal(pkg.gypfile, true);
  assert.equal(pkg.bin && pkg.bin['hid-handle'], './bin/hid-handle.js');
  assert.equal(pkg.exports && pkg.exports['.'] && pkg.exports['.'].types, './index.d.ts');
  assert.equal(pkg.exports && pkg.exports['.'] && pkg.exports['.'].require, './main.js');
  assert.ok(Array.isArray(pkg.files));
  assert.ok(pkg.files.includes('bin/'));
  assert.ok(pkg.files.includes('prebuilds/'));
  assert.ok(pkg.files.includes('lib/'));
  assert.ok(pkg.files.includes('main.js'));
  assert.ok(pkg.files.includes('index.d.ts'));
  assert.ok(pkg.files.includes('binding.gyp'));
  assert.ok(pkg.files.includes('src/'));
  assert.ok(pkg.files.includes('hidapi/'));
  assert.equal('node-gyp-build' in (pkg.dependencies || {}), true);
  assert.equal('string-random' in (pkg.dependencies || {}), false);

  const dtsPath = path.join(ROOT, 'index.d.ts');
  assert.ok(fs.existsSync(dtsPath), 'index.d.ts must exist');
  const dts = fs.readFileSync(dtsPath, 'utf8');
  for (const symbol of [
    'export interface DeviceInfo',
    'export interface ObjAttr',
    'export interface HidHandleBinding',
    'export function HidHandle()',
    'export function loadBinding()',
    'export function initHidHandle(',
  ]) {
    assert.ok(dts.includes(symbol), `index.d.ts should declare "${symbol}"`);
  }

  assert.ok(fs.existsSync(path.join(ROOT, 'LICENSE')), 'MIT LICENSE file must exist');
});
