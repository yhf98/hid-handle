#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include <hidapi.h>
#include <mutex>
#include <vector>

#include "hidhandle.h"
#include "hmi/hmi_hid.h"
#include "hmi/hmi_core.h"
#include "hmi/hmi_packet.h"

namespace
{
	std::mutex g_hid_mutex;
	hid_device *hid_handle = NULL;
	bool g_hid_initialized = false;
	unsigned short g_vendor_id = HID_DEFAULT_VID;
	unsigned short g_product_id = HID_DEFAULT_PID;

	int hid_open_locked(unsigned short vid, unsigned short pid)
	{
		if (vid == 0 || pid == 0)
		{
			printf("invalid hid vid/pid (vid=0x%04x, pid=0x%04x): wildcard open is disallowed.\n", vid, pid);
			return -1;
		}
		if (hid_handle == NULL)
		{
			if (!g_hid_initialized)
			{
				if (hid_init() != 0)
				{
					printf("hid_init error!\n");
					return -1;
				}
				g_hid_initialized = true;
			}
			hid_handle = hid_open(vid, pid, NULL);
			if (hid_handle == NULL)
			{
				printf("open hid error (vid=0x%04x, pid=0x%04x)!\n", vid, pid);
				return -1;
			}
			hid_set_nonblocking(hid_handle, 0);
		}
		return 0;
	}

	void hid_close_locked()
	{
		if (hid_handle != NULL)
		{
			hid_close(hid_handle);
			hid_handle = NULL;
		}
	}
} // namespace

void hid_set_vid_pid(unsigned short vid, unsigned short pid)
{
	if (vid == 0 || pid == 0)
	{
		return;
	}
	std::lock_guard<std::mutex> lock(g_hid_mutex);
	g_vendor_id = vid;
	g_product_id = pid;
}

void hid_cleanup_all(void)
{
	std::lock_guard<std::mutex> lock(g_hid_mutex);
	hid_close_locked();
	if (g_hid_initialized)
	{
		hid_exit();
		g_hid_initialized = false;
	}
}

int hid_handle_init(void)
{
	std::lock_guard<std::mutex> lock(g_hid_mutex);
	return hid_open_locked(g_vendor_id, g_product_id);
}

int hid_state_handle(void)
{
	std::lock_guard<std::mutex> lock(g_hid_mutex);
	if (hid_open_locked(g_vendor_id, g_product_id) != 0)
	{
		return -1;
	}
	hid_close_locked();
	return 0;
}

int hid_state_handle(unsigned short vid, unsigned short pid)
{
	if (vid == 0 || pid == 0)
	{
		return -1;
	}
	std::lock_guard<std::mutex> lock(g_hid_mutex);
	g_vendor_id = vid;
	g_product_id = pid;
	if (hid_open_locked(g_vendor_id, g_product_id) != 0)
	{
		return -1;
	}
	hid_close_locked();
	return 0;
}

device_info_t get_hid_device_info(void)
{
	std::lock_guard<std::mutex> lock(g_hid_mutex);
	device_info_t device_info;
	memset(&device_info, 0, sizeof(device_info));

	if (hid_open_locked(g_vendor_id, g_product_id) != 0)
	{
		return device_info;
	}

	constexpr size_t kMaxWchars = sizeof(device_info.manufact) / sizeof(device_info.manufact[0]);
	int string_index = 1;

	hid_get_manufacturer_string(hid_handle, device_info.manufact, kMaxWchars);
	hid_get_product_string(hid_handle, device_info.product, kMaxWchars);
	hid_get_serial_number_string(hid_handle, device_info.serial_num, kMaxWchars);
	hid_get_indexed_string(hid_handle, string_index, device_info.indexed, kMaxWchars);

	device_info.manufact[kMaxWchars - 1] = L'\0';
	device_info.product[kMaxWchars - 1] = L'\0';
	device_info.serial_num[kMaxWchars - 1] = L'\0';
	device_info.indexed[kMaxWchars - 1] = L'\0';

	printf("manufact     = %ls\n", device_info.manufact);
	printf("product      = %ls\n", device_info.product);
	printf("serial_num   = %ls\n", device_info.serial_num);
	printf("indexed      = %ls\n", device_info.indexed);

	hid_close_locked();
	return device_info;
}

int hid_write_file_handle(const char *full_path, const char *file_name, unsigned int file_type)
{
	std::lock_guard<std::mutex> lock(g_hid_mutex);
	int ret = hid_open_locked(g_vendor_id, g_product_id);
	if (ret != 0)
	{
		return ret;
	}

	ret = hid_write_file(hid_handle, full_path, file_name, file_type);
	hid_close_locked();
	return ret;
}

int hid_write_buff_handle(unsigned char *buff, const unsigned int buff_len, unsigned int file_type)
{
	std::lock_guard<std::mutex> lock(g_hid_mutex);
	int ret = hid_open_locked(g_vendor_id, g_product_id);
	if (ret != 0)
	{
		return ret;
	}

	ret = hid_write_buff(hid_handle, buff, buff_len, file_type);
	hid_close_locked();
	return ret;
}

int hid_io_control_handle(unsigned int cmd, const char *file_name, char *reserve, unsigned int rese_len)
{
	std::lock_guard<std::mutex> lock(g_hid_mutex);
	int ret = hid_open_locked(g_vendor_id, g_product_id);
	if (ret != 0)
	{
		return ret;
	}

	ret = hid_io_control(hid_handle, cmd, file_name, reserve, rese_len);
	hid_close_locked();
	return ret;
}

int hmi_send_wifi_info_handle(const char *wifiname, const char *wifipasswd)
{
	std::lock_guard<std::mutex> lock(g_hid_mutex);
	int ret = hid_open_locked(g_vendor_id, g_product_id);
	if (ret != 0)
	{
		return ret;
	}

	ret = hmi_send_wifi_info(hid_handle, wifiname, wifipasswd);
	hid_close_locked();
	return ret;
}

int generate_ui_handle(std::vector<obj_attr_t> &paras, const char *pkg_path, const char *wifi_name, const char *wifi_pwd)
{
	std::lock_guard<std::mutex> lock(g_hid_mutex);
	int ret = hid_open_locked(g_vendor_id, g_product_id);
	if (ret != 0)
	{
		return ret;
	}

	hmi_init();
	hmi_config_wifi_info(wifi_name, wifi_pwd);

	hmi_page_t *page = hmi_page_get_default(0);
	for (const auto &obj : paras)
	{
		hmi_add_obj(page, obj);
		printf("#obj.obj_id=%u\tobj.obj_data=%s\n", obj.obj_id, obj.obj_data);
	}
	ret = hmi_packet_file(page, pkg_path);

	hid_close_locked();
	return ret;
}

int hmi_page_update_elem_var_handle(unsigned int id, obj_attr_t para)
{
	(void)id;
	(void)para;

	std::lock_guard<std::mutex> lock(g_hid_mutex);
	int ret = hid_open_locked(g_vendor_id, g_product_id);
	if (ret != 0)
	{
		return ret;
	}

	char control_buff[24] = {0};
	srand(static_cast<unsigned int>(time(NULL)));
	unsigned int vars[4] = {
		static_cast<unsigned int>(rand() % 100),
		static_cast<unsigned int>(rand() % 100),
		static_cast<unsigned int>(rand() % 100),
		static_cast<unsigned int>(rand() % 100),
	};
	const char *labels[4] = {"memory", "cpu", "net", "disk"};

	for (unsigned int i = 0; i < 4; i++)
	{
		memset(control_buff, 0, sizeof(control_buff));
		unsigned int page_id = 0;
		unsigned int elem_id = 0x07u + i;
		unsigned int data_type = HMI_OBJ_DATA_BUFF;
		unsigned int elem_data_len = 3;

		control_buff[0] = static_cast<char>((page_id >> 0) & 0xff);
		control_buff[1] = static_cast<char>((page_id >> 8) & 0xff);
		control_buff[2] = static_cast<char>((elem_id >> 0) & 0xff);
		control_buff[3] = static_cast<char>((elem_id >> 8) & 0xff);
		control_buff[4] = static_cast<char>((data_type >> 0) & 0xff);
		control_buff[5] = static_cast<char>((data_type >> 8) & 0xff);
		control_buff[6] = static_cast<char>((elem_data_len >> 0) & 0xff);
		control_buff[7] = static_cast<char>((elem_data_len >> 8) & 0xff);

		snprintf(control_buff + 8, sizeof(control_buff) - 8, "%s:%u%%", labels[i], vars[i]);
		ret = hid_io_control(hid_handle, CMD_ELEM_UPDATE, " ", control_buff, sizeof(control_buff));
		if (ret != SYS_SUCCEED)
		{
			break;
		}
	}

	hid_close_locked();
	return ret;
}

int hmi_unpacket_file_handle(const char *filepath, const char *out_path)
{
	std::lock_guard<std::mutex> lock(g_hid_mutex);
	int ret = hid_open_locked(g_vendor_id, g_product_id);
	if (ret != 0)
	{
		return ret;
	}

	ret = hmi_unpacket_file(filepath, out_path);
	hid_close_locked();
	return ret;
}

int hmi_update_obj_var_handle(void)
{
	std::lock_guard<std::mutex> lock(g_hid_mutex);
	int ret = hid_open_locked(g_vendor_id, g_product_id);
	if (ret != 0)
	{
		return ret;
	}

	char control_buff[64] = {0};

	srand(static_cast<unsigned int>(time(NULL)));
	unsigned int var0 = static_cast<unsigned int>(rand() % 100);
	unsigned int var1 = static_cast<unsigned int>(rand() % 100);
	unsigned int var2 = static_cast<unsigned int>(rand() % 100);

	unsigned int page_id = 0;
	unsigned int elem_id = 8;
	unsigned int data_type = HMI_OBJ_DATA_DEFAULT;
	unsigned int elem_data_len = 3;

	// Preserved >> 7 shifts for firmware wire compatibility
	control_buff[0] = static_cast<char>((page_id >> 0) & 0xff);
	control_buff[1] = static_cast<char>((page_id >> 7) & 0xff);
	control_buff[2] = static_cast<char>((elem_id >> 0) & 0xff);
	control_buff[3] = static_cast<char>((elem_id >> 7) & 0xff);
	control_buff[4] = static_cast<char>((data_type >> 0) & 0xff);
	control_buff[5] = static_cast<char>((data_type >> 7) & 0xff);
	control_buff[6] = static_cast<char>((elem_data_len >> 0) & 0xff);
	control_buff[7] = static_cast<char>((elem_data_len >> 7) & 0xff);
	control_buff[8] = static_cast<char>((var0 >> 0) & 0xff);
	control_buff[9] = static_cast<char>((var0 >> 7) & 0xff);
	control_buff[10] = static_cast<char>((var1 >> 0) & 0xff);
	control_buff[11] = static_cast<char>((var1 >> 7) & 0xff);
	control_buff[12] = static_cast<char>((var2 >> 0) & 0xff);
	control_buff[13] = static_cast<char>((var2 >> 7) & 0xff);

	ret = hid_io_control(hid_handle, CMD_ELEM_UPDATE, " ", control_buff, sizeof(control_buff));
	hid_close_locked();
	return ret;
}

int hmi_update_screen_data(unsigned int elem_id, const char *data)
{
	std::lock_guard<std::mutex> lock(g_hid_mutex);
	int ret = hid_open_locked(g_vendor_id, g_product_id);
	if (ret != 0)
	{
		return ret;
	}

	unsigned int page_id = 0;
	unsigned int data_type = HMI_OBJ_DATA_BUFF;
	unsigned int elem_data_len = 3;

	char control_buff[64] = {0};

	control_buff[0] = static_cast<char>((page_id >> 0) & 0xff);
	control_buff[1] = static_cast<char>((page_id >> 8) & 0xff);
	control_buff[2] = static_cast<char>((elem_id >> 0) & 0xff);
	control_buff[3] = static_cast<char>((elem_id >> 8) & 0xff);
	control_buff[4] = static_cast<char>((data_type >> 0) & 0xff);
	control_buff[5] = static_cast<char>((data_type >> 8) & 0xff);
	control_buff[6] = static_cast<char>((elem_data_len >> 0) & 0xff);
	control_buff[7] = static_cast<char>((elem_data_len >> 8) & 0xff);

	snprintf(control_buff + 8, sizeof(control_buff) - 8, "%s", data ? data : "");

	ret = hid_io_control(hid_handle, CMD_ELEM_UPDATE, " ", control_buff, sizeof(control_buff));
	hid_close_locked();
	return ret;
}

int hmi_batch_update_screen_data(std::vector<obj_attr_t> &paras)
{
	std::lock_guard<std::mutex> lock(g_hid_mutex);
	int ret = hid_open_locked(g_vendor_id, g_product_id);
	if (ret != 0)
	{
		return ret;
	}

	char control_buff[512] = {0};

	for (const auto &obj : paras)
	{
		memset(control_buff, 0, sizeof(control_buff));
		unsigned int page_id = 0;
		unsigned int elem_id = obj.obj_id;
		unsigned int data_type = HMI_OBJ_DATA_BUFF;
		unsigned int elem_data_len = 3;

		control_buff[0] = static_cast<char>((page_id >> 0) & 0xff);
		control_buff[1] = static_cast<char>((page_id >> 8) & 0xff);
		control_buff[2] = static_cast<char>((elem_id >> 0) & 0xff);
		control_buff[3] = static_cast<char>((elem_id >> 8) & 0xff);
		control_buff[4] = static_cast<char>((data_type >> 0) & 0xff);
		control_buff[5] = static_cast<char>((data_type >> 8) & 0xff);
		control_buff[6] = static_cast<char>((elem_data_len >> 0) & 0xff);
		control_buff[7] = static_cast<char>((elem_data_len >> 8) & 0xff);

		snprintf(control_buff + 8, sizeof(control_buff) - 8, "%s", obj.obj_data);
		ret = hid_io_control(hid_handle, CMD_ELEM_UPDATE, " ", control_buff, sizeof(control_buff));
		if (ret != SYS_SUCCEED)
		{
			hid_close_locked();
			return ret;
		}
	}

	for (const auto &obj : paras)
	{
		memset(control_buff, 0, sizeof(control_buff));
		unsigned int page_id = 0;
		unsigned int elem_id = obj.obj_id;
		unsigned int data_type = HMI_OBJ_DATA_DEFAULT;
		unsigned int elem_data_len = 3;

		control_buff[0] = static_cast<char>((page_id >> 0) & 0xff);
		control_buff[1] = static_cast<char>((page_id >> 8) & 0xff);
		control_buff[2] = static_cast<char>((elem_id >> 0) & 0xff);
		control_buff[3] = static_cast<char>((elem_id >> 8) & 0xff);
		control_buff[4] = static_cast<char>((data_type >> 0) & 0xff);
		control_buff[5] = static_cast<char>((data_type >> 8) & 0xff);
		control_buff[6] = static_cast<char>((elem_data_len >> 0) & 0xff);
		control_buff[7] = static_cast<char>((elem_data_len >> 8) & 0xff);

		// Preserved >> 7 shift for firmware wire compatibility
		control_buff[8] = static_cast<char>((obj.obj_var[0] >> 0) & 0xff);
		control_buff[9] = static_cast<char>((obj.obj_var[0] >> 7) & 0xff);

		ret = hid_io_control(hid_handle, CMD_ELEM_UPDATE, " ", control_buff, sizeof(control_buff));
		if (ret != SYS_SUCCEED)
		{
			hid_close_locked();
			return ret;
		}
	}

	hid_close_locked();
	return ret;
}

int hmi_create_obj_test_handle(void)
{
	std::lock_guard<std::mutex> lock(g_hid_mutex);
	int ret = hid_open_locked(g_vendor_id, g_product_id);
	if (ret != 0)
	{
		return ret;
	}

	hmi_init();

	obj_attr_t para;
	memset(&para, 0, sizeof(obj_attr_t));
	para.obj_id = 0x01;
	para.obj_type = HMI_OBJ_TYPE_LABEL;
	para.obj_x = 0;
	para.obj_y = 25;
	para.obj_w = 192;
	para.obj_h = 20;
	para.obj_opa = 0;
	para.obj_r = 0;
	para.obj_g = 0;
	para.obj_b = 255;
	para.obj_font_size = 0;
	para.obj_font_r = 255;
	para.obj_font_g = 0;
	para.obj_font_b = 0;
	para.obj_time = 200;
	para.obj_range_min = 0;
	para.obj_range_max = 100;
	para.obj_event = HMI_OBJ_EVENT_NETTIME_DAY;
	para.obj_action = 0;

	ret = hmi_add_obj(hmi_page_get_default(0), para);
	hid_close_locked();
	return ret;
}

int test_handle(void)
{
	return 0;
}

int async_test_handle(void)
{
	return 0;
}

int format_device_handle(void)
{
	std::lock_guard<std::mutex> lock(g_hid_mutex);
	int ret = hid_open_locked(g_vendor_id, g_product_id);
	if (ret != 0)
	{
		return ret;
	}

	ret = hmi_del_all_file(hid_handle);
	hid_close_locked();
	return ret;
}

int hmi_progress_png_create_test(void)
{
	std::lock_guard<std::mutex> lock(g_hid_mutex);
	int ret = hid_open_locked(g_vendor_id, g_product_id);
	if (ret != 0)
	{
		return ret;
	}

	hmi_init();
	hmi_config_wifi_info("example-wifi", "example-password");

	hmi_page_t *page = hmi_page_get_default(0);

	obj_attr_t para;
	memset(&para, 0, sizeof(obj_attr_t));

	para.obj_id = 1;
	para.obj_type = HMI_OBJ_TYPE_PROGRESS_PNG;
	para.obj_x = 640;
	para.obj_y = 0;
	para.obj_w = 200;
	para.obj_h = 40;
	para.obj_opa = 255;
	para.obj_range_max = 100;
	para.obj_progress_interval = 3;
	para.obj_time = 500;
	para.obj_var[0] = 0;

	for (unsigned int i = 0; i < para.obj_progress_interval && i < MAX_OBJ_PROGRESS_LEN; i++)
	{
		snprintf(para.obj_progress_name[i], sizeof(para.obj_progress_name[i]), "%u.png", i);
	}

	snprintf(para.obj_rule_name[0], sizeof(para.obj_rule_name[0]), "%s", "Sun");
	snprintf(para.obj_rule_name[1], sizeof(para.obj_rule_name[1]), "%s", "Rain");
	snprintf(para.obj_rule_name[2], sizeof(para.obj_rule_name[2]), "%s", "Cloudy");

	para.obj_event = HMI_OBJ_EVENT_URL_DATA;
	para.obj_action = 0;
	snprintf(para.obj_url, sizeof(para.obj_url), "%s", "https://example.invalid/weather");
	snprintf(para.obj_field, sizeof(para.obj_field), "%s", "weather");

	hmi_add_obj(page, para);
	ret = hmi_packet_file(page, "./dist");

	hid_close_locked();
	return ret;
}
