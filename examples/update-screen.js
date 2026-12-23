'use strict';

/**
 * Send a one-shot batch screen widget update to a connected HMI HID device.
 *
 * Usage:
 *   node examples/update-screen.js [elemId] [value]
 */

const { HidHandle } = require('../main');

async function run() {
  const elemId = Number(process.argv[2] || 17);
  const textValue = String(process.argv[3] || '42');
  const numValue = Number.isFinite(Number(textValue)) ? Number(textValue) : 0;

  const elements = [
    {
      obj_id: elemId,
      obj_type: 3,
      obj_name: `widget_${elemId}`,
      obj_x: 0,
      obj_y: 0,
      obj_w: 960,
      obj_h: 320,
      obj_opa: 255,
      obj_r: 255,
      obj_g: 255,
      obj_b: 255,
      obj_opa_2: 255,
      obj_r_2: 0,
      obj_g_2: 0,
      obj_b_2: 0,
      obj_opa_3: 255,
      obj_r_3: 38,
      obj_g_3: 136,
      obj_b_3: 255,
      obj_font_name: '',
      obj_font_size: 20,
      obj_font_r: 0,
      obj_font_g: 0,
      obj_font_b: 0,
      obj_range_min: 0,
      obj_range_max: 100,
      obj_width: 960,
      obj_time: 500,
      obj_var: [numValue],
      obj_data: textValue,
      obj_rule_name: [],
      obj_progress_name: [],
    },
  ];

  const hid = await HidHandle();
  const res = await hid.update_screen_data_async(elements);
  console.log('Batch update result:', res);
}

run().catch((err) => {
  console.error(err);
  process.exitCode = 1;
});
