'use strict';

/**
 * Pack HMI UI widget definitions into an `.hbin` bundle and optionally upload it.
 *
 * Usage:
 *   node examples/generate-ui.js <pkgDir> [wifiSsid] [wifiPass] [--upload]
 *   HMI_PKG_DIR=./ui HMI_WIFI_SSID=... HMI_WIFI_PASS=... node examples/generate-ui.js
 */

const path = require('node:path');
const { HidHandle } = require('../main');

async function run() {
  const args = process.argv.slice(2).filter((a) => a !== '--upload');
  const shouldUpload = process.argv.includes('--upload');

  const pkgDir = path.resolve(args[0] || process.env.HMI_PKG_DIR || './ui');
  const wifiSsid = args[1] || process.env.HMI_WIFI_SSID || '';
  const wifiPass = args[2] || process.env.HMI_WIFI_PASS || '';

  const elements = [
    {
      obj_id: 1,
      obj_type: 12,
      obj_name: '',
      obj_wifi_name: wifiSsid,
      obj_wifi_pass: wifiPass,
      obj_x: 0,
      obj_y: 0,
      obj_w: 100,
      obj_h: 40,
      obj_opa: 255,
      obj_r: 255,
      obj_g: 255,
      obj_b: 255,
      obj_font_size: 20,
      obj_range_min: 0,
      obj_range_max: 5,
      obj_width: 100,
      obj_point_x_num: 5,
      obj_point_y_num: 5,
      obj_time: 3000,
      obj_var: [0],
      obj_data: '',
      obj_rule_name: [],
      obj_progress_name: [],
      obj_is_stock: 0,
    },
    {
      obj_id: 2,
      obj_type: 1,
      obj_name: 'status_label',
      obj_x: 40,
      obj_y: 40,
      obj_w: 240,
      obj_h: 40,
      obj_opa: 255,
      obj_r: 255,
      obj_g: 255,
      obj_b: 255,
      obj_font_size: 20,
      obj_data: 'Hello HMI',
      obj_var: [0],
      obj_rule_name: [],
      obj_progress_name: [],
      obj_is_stock: 0,
    },
  ];

  const hid = await HidHandle();
  const genRes = hid.generate_ui_handle(elements, pkgDir, wifiSsid, wifiPass);
  console.log('generate_ui_handle:', genRes);

  if (shouldUpload && genRes === 0) {
    const hbinPath = path.join(pkgDir, 'hbin', 'hmi_res.hbin');
    const uploadRes = await hid.hid_write_file_async_handle(hbinPath, 'hmi_res.hbin', 9);
    console.log('hid_write_file_async_handle:', uploadRes);
  }
}

run().catch((err) => {
  console.error(err);
  process.exitCode = 1;
});
