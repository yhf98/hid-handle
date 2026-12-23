#ifndef HIDHANDLE_H
#define HIDHANDLE_H

#include <vector>
#include "hmi/hmi_core.h"

constexpr unsigned short HID_DEFAULT_VID = 0x264a;
constexpr unsigned short HID_DEFAULT_PID = 0x232a;

void hid_set_vid_pid(unsigned short vid, unsigned short pid);
void hid_cleanup_all(void);

int hid_write_file_handle(const char *full_path, const char *file_name, unsigned int file_type);
int hid_io_control_handle(unsigned int cmd, const char *file_name, char *reserve, unsigned int rese_len);
int hid_write_buff_handle(unsigned char *buff, const unsigned int buff_len, unsigned int file_type);
int hmi_send_wifi_info_handle(const char *wifiname, const char *wifipasswd);
int generate_ui_handle(std::vector<obj_attr_t> &paras, const char *pkg_path, const char *wifi_name, const char *wifi_pwd);
int hmi_page_update_elem_var_handle(unsigned int id, obj_attr_t para);
int hmi_unpacket_file_handle(const char *filepath, const char *out_path);
int hmi_update_obj_var_handle(void);
int hmi_update_screen_data(unsigned int elem_id, const char *data);
int hmi_batch_update_screen_data(std::vector<obj_attr_t> &paras);
int hmi_create_obj_test_handle(void);
int test_handle(void);
int async_test_handle(void);
device_info_t get_hid_device_info(void);
int hid_handle_init(void);
int hid_state_handle(void);
int hid_state_handle(unsigned short vid, unsigned short pid);
int format_device_handle(void);
int hmi_progress_png_create_test(void);

#endif
