'use strict';

const test = require('node:test');
const assert = require('node:assert/strict');
const { loadBinding } = require('../main');

const EXPECTED_EXPORTS = [
  'hid_write_file_handle',
  'hid_write_buff_handle',
  'hid_io_control_handle',
  'hmi_send_wifi_info_handle',
  'hmi_send_wifi_info_async_handle',
  'generate_ui_handle',
  'hmi_page_update_elem_var_handle',
  'hmi_unpacket_file_handle',
  'hmi_update_obj_var_handle',
  'hmi_update_screen_data',
  'hmi_batch_update_screen_data',
  'hmi_create_obj_test_handle',
  'test_handle',
  'testAsync',
  'hid_write_file_async_handle',
  'hid_init_handle',
  'get_device_info',
  'format_device_handle',
  'test_fresh_handle',
  'update_screen_data_async',
];

test('native addon loads and exposes all 20 expected N-API functions', () => {
  const binding = loadBinding();
  assert.equal(typeof binding, 'object');
  assert.notEqual(binding, null);

  for (const name of EXPECTED_EXPORTS) {
    assert.equal(
      typeof binding[name],
      'function',
      `Expected native export "${name}" to be a function`
    );
  }
});

test('hid_init_handle and get_device_info handle missing hardware safely', () => {
  const binding = loadBinding();

  const statusDefault = binding.hid_init_handle();
  assert.equal(typeof statusDefault, 'number');

  // Non-existent VID/PID must return a numeric status code without crashing
  const statusCustom = binding.hid_init_handle(0x0000, 0x0000);
  assert.equal(typeof statusCustom, 'number');
  assert.notEqual(statusCustom, 0);

  const info = binding.get_device_info();
  assert.equal(typeof info, 'object');
  assert.notEqual(info, null);
  for (const key of ['manufact', 'product', 'serial_num', 'indexed']) {
    assert.equal(typeof info[key], 'string', `DeviceInfo.${key} should be a string`);
  }
});

test('synchronous methods validate bad arguments cleanly without crashing', () => {
  const binding = loadBinding();

  assert.throws(() => binding.generate_ui_handle('not-an-array'), TypeError);
  assert.throws(() => binding.hmi_batch_update_screen_data('not-an-array'), TypeError);
  assert.throws(() => binding.hmi_batch_update_screen_data([123]), TypeError);
});

test('async methods return real Promises and settle cleanly without hardware', async () => {
  const binding = loadBinding();

  const wifiPromise = binding.hmi_send_wifi_info_async_handle('TestSSID', 'TestPass');
  assert.ok(wifiPromise instanceof Promise, 'hmi_send_wifi_info_async_handle must return a Promise');
  await wifiPromise.then(
    (code) => assert.equal(typeof code, 'number'),
    (err) => assert.ok(err instanceof Error || err !== undefined)
  );

  const writePromise = binding.hid_write_file_async_handle(
    '/nonexistent/hid-handle-test.hbin',
    'hid-handle-test.hbin',
    1
  );
  assert.ok(writePromise instanceof Promise, 'hid_write_file_async_handle must return a Promise');
  await writePromise.then(
    (code) => assert.equal(typeof code, 'number'),
    (err) => assert.ok(err instanceof Error || err !== undefined)
  );

  const batchPromise = binding.update_screen_data_async([
    {
      obj_id: 1,
      obj_type: 1,
      obj_name: 'demo_label',
      obj_data: 'hello',
    },
  ]);
  assert.ok(batchPromise instanceof Promise, 'update_screen_data_async must return a Promise');
  await batchPromise.then(
    (code) => assert.equal(typeof code, 'number'),
    (err) => assert.ok(err instanceof Error || err !== undefined)
  );
});

test('update_screen_data_async rejects or throws cleanly on invalid input', async () => {
  const binding = loadBinding();

  let threwSync = false;
  let promise;
  try {
    promise = binding.update_screen_data_async('not-an-array');
  } catch (err) {
    threwSync = true;
    assert.ok(err instanceof TypeError);
  }

  if (!threwSync) {
    assert.ok(promise instanceof Promise);
    await assert.rejects(promise);
  }
});
