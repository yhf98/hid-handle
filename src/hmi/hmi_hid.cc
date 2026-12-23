#include <chrono>
#include <cstdint>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include <hidapi.h>

#include "hmi_hid.h"
#include "hmi_core.h"

namespace
{
	constexpr int HID_MAX_ACK_RETRIES = 20;
	constexpr int HID_ACK_TIMEOUT_MS = 100;

	uint64_t get_tick_ms()
	{
		using namespace std::chrono;
		return static_cast<uint64_t>(
			duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count());
	}

	int send_packet_with_ack(hid_device *hid_handle, const tran_packet_t *m_packet, ack_packet_t *a_packet)
	{
		if (!hid_handle || !m_packet || !a_packet)
		{
			return SYS_PARA_ERROR;
		}

		for (int attempt = 0; attempt < HID_MAX_ACK_RETRIES; ++attempt)
		{
			memset(a_packet, 0, sizeof(ack_packet_t));
			a_packet->err_code = TRAN_ERR_NUKNOWN;

			int wret = hid_write(hid_handle, reinterpret_cast<const unsigned char *>(m_packet), HID_WRITE_BUFF_LEN);
			if (wret == -1)
			{
				printf("device write error.\n");
				return SYS_DEVICE_ERROR;
			}

			int rret = hid_read_timeout(
				hid_handle,
				reinterpret_cast<unsigned char *>(a_packet),
				HID_READ_BUFF_LEN,
				HID_ACK_TIMEOUT_MS);

			if (rret < 0)
			{
				printf("device read error.\n");
				return SYS_DEVICE_ERROR;
			}

			if (rret == 0)
			{
				// Timeout waiting for ACK; retry up to HID_MAX_ACK_RETRIES
				continue;
			}

			switch (a_packet->err_code)
			{
			case TRAN_NO_ERR:
				return SYS_SUCCEED;
			case TRAN_ERR_TIMEOUT:
				return SYS_FAILED;
			case TRAN_ERR_CRC:
			case TRAN_ERR_HEAD:
			case TRAN_ERR_NUKNOWN:
			default:
				break;
			}
		}

		printf("hid ack timeout after %d retries (tran_index=%u).\n", HID_MAX_ACK_RETRIES, m_packet->tran_index);
		return SYS_FAILED;
	}
} // namespace

static const unsigned char crc8Table[256] =
{
	0x00, 0x07, 0x0E, 0x09, 0x1C, 0x1B, 0x12, 0x15, 0x38, 0x3F, 0x36, 0x31, 0x24, 0x23, 0x2A, 0x2D,
	0x70, 0x77, 0x7E, 0x79, 0x6C, 0x6B, 0x62, 0x65, 0x48, 0x4F, 0x46, 0x41, 0x54, 0x53, 0x5A, 0x5D,
	0xE0, 0xE7, 0xEE, 0xE9, 0xFC, 0xFB, 0xF2, 0xF5, 0xD8, 0xDF, 0xD6, 0xD1, 0xC4, 0xC3, 0xCA, 0xCD,
	0x90, 0x97, 0x9E, 0x99, 0x8C, 0x8B, 0x82, 0x85, 0xA8, 0xAF, 0xA6, 0xA1, 0xB4, 0xB3, 0xBA, 0xBD,
	0xC7, 0xC0, 0xC9, 0xCE, 0xDB, 0xDC, 0xD5, 0xD2, 0xFF, 0xF8, 0xF1, 0xF6, 0xE3, 0xE4, 0xED, 0xEA,
	0xB7, 0xB0, 0xB9, 0xBE, 0xAB, 0xAC, 0xA5, 0xA2, 0x8F, 0x88, 0x81, 0x86, 0x93, 0x94, 0x9D, 0x9A,
	0x27, 0x20, 0x29, 0x2E, 0x3B, 0x3C, 0x35, 0x32, 0x1F, 0x18, 0x11, 0x16, 0x03, 0x04, 0x0D, 0x0A,
	0x57, 0x50, 0x59, 0x5E, 0x4B, 0x4C, 0x45, 0x42, 0x6F, 0x68, 0x61, 0x66, 0x73, 0x74, 0x7D, 0x7A,
	0x89, 0x8E, 0x87, 0x80, 0x95, 0x92, 0x9B, 0x9C, 0xB1, 0xB6, 0xBF, 0xB8, 0xAD, 0xAA, 0xA3, 0xA4,
	0xF9, 0xFE, 0xF7, 0xF0, 0xE5, 0xE2, 0xEB, 0xEC, 0xC1, 0xC6, 0xCF, 0xC8, 0xDD, 0xDA, 0xD3, 0xD4,
	0x69, 0x6E, 0x67, 0x60, 0x75, 0x72, 0x7B, 0x7C, 0x51, 0x56, 0x5F, 0x58, 0x4D, 0x4A, 0x43, 0x44,
	0x19, 0x1E, 0x17, 0x10, 0x05, 0x02, 0x0B, 0x0C, 0x21, 0x26, 0x2F, 0x28, 0x3D, 0x3A, 0x33, 0x34,
	0x4E, 0x49, 0x40, 0x47, 0x52, 0x55, 0x5C, 0x5B, 0x76, 0x71, 0x78, 0x7F, 0x6A, 0x6D, 0x64, 0x63,
	0x3E, 0x39, 0x30, 0x37, 0x22, 0x25, 0x2C, 0x2B, 0x06, 0x01, 0x08, 0x0F, 0x1A, 0x1D, 0x14, 0x13,
	0xAE, 0xA9, 0xA0, 0xA7, 0xB2, 0xB5, 0xBC, 0xBB, 0x96, 0x91, 0x98, 0x9F, 0x8A, 0x8D, 0x84, 0x83,
	0xDE, 0xD9, 0xD0, 0xD7, 0xC2, 0xC5, 0xCC, 0xCB, 0xE6, 0xE1, 0xE8, 0xEF, 0xFA, 0xFD, 0xF4, 0xF3
};

unsigned char crc8_calc(const unsigned char *pdata, unsigned int len)
{
	unsigned char crc8 = 0xff;

	while (len--)
	{
		crc8 = crc8 ^ (*pdata);
		crc8 = crc8Table[crc8];
		pdata++;
	}

	return crc8;
}

int hid_io_control(hid_device *hid_handle, unsigned int cmd, const char *file_name, char *control_buff, unsigned int control_buff_len)
{
	if (!hid_handle)
	{
		printf("hid device error.\n");
		return SYS_DEVICE_ERROR;
	}
	if (!file_name || !control_buff)
	{
		printf("para error.\n");
		return SYS_PARA_ERROR;
	}
	if (control_buff_len < 16 || control_buff_len > READ_DATA_LEN)
	{
		printf("para error.\n");
		return SYS_PARA_ERROR;
	}

	size_t file_len_sz = strlen(file_name);
	if (file_len_sz > READ_DATA_LEN || (9u + control_buff_len + static_cast<unsigned int>(file_len_sz)) > READ_DATA_LEN)
	{
		printf("para overflow error.\n");
		return SYS_PARA_ERROR;
	}
	unsigned int file_len = static_cast<unsigned int>(file_len_sz);

	tran_packet_t m_packet;
	ack_packet_t a_packet;
	memset(&m_packet, 0, sizeof(tran_packet_t));
	memset(&a_packet, 0, sizeof(ack_packet_t));

	uint64_t time_s = get_tick_ms();

	m_packet.hid_ep_id = HID_END_POINT;
	m_packet.start_byte = TRAN_END_FRAME_HEDA;
	m_packet.tran_type = TRAN_TYPE_CMD;
	m_packet.err_code = 0;
	m_packet.tran_index = 0;
	m_packet.end_byte = TRAN_END_FRAME_TAIL;

	m_packet.tran_data[0] = static_cast<unsigned char>(cmd & 0xff);

	m_packet.tran_data[1] = static_cast<unsigned char>((control_buff_len & 0xff000000u) >> 24);
	m_packet.tran_data[2] = static_cast<unsigned char>((control_buff_len & 0x00ff0000u) >> 16);
	m_packet.tran_data[3] = static_cast<unsigned char>((control_buff_len & 0x0000ff00u) >> 8);
	m_packet.tran_data[4] = static_cast<unsigned char>((control_buff_len & 0x000000ffu) >> 0);
	memcpy(&m_packet.tran_data[5], control_buff, control_buff_len);

	m_packet.tran_data[5 + control_buff_len] = static_cast<unsigned char>((file_len & 0xff000000u) >> 24);
	m_packet.tran_data[6 + control_buff_len] = static_cast<unsigned char>((file_len & 0x00ff0000u) >> 16);
	m_packet.tran_data[7 + control_buff_len] = static_cast<unsigned char>((file_len & 0x0000ff00u) >> 8);
	m_packet.tran_data[8 + control_buff_len] = static_cast<unsigned char>((file_len & 0x000000ffu) >> 0);
	if (file_len > 0)
	{
		memcpy(&m_packet.tran_data[9 + control_buff_len], file_name, file_len);
	}

	m_packet.tran_data_len = control_buff_len + file_len + 4 + 4 + 1;
	m_packet.crc8 = crc8_calc(reinterpret_cast<const unsigned char *>(&m_packet), CRC_CALC_LEN);

	int ret = send_packet_with_ack(hid_handle, &m_packet, &a_packet);
	if (ret != SYS_SUCCEED)
	{
		return ret;
	}

	uint64_t time_e = get_tick_ms();
	printf("io control succeed, time=%llu ms.\n", static_cast<unsigned long long>(time_e - time_s));
	return SYS_SUCCEED;
}

int hid_write_buff(hid_device *hid_handle, unsigned char *buff, const unsigned int buff_len, unsigned int file_type)
{
	if (!hid_handle)
	{
		printf("hid device error.\n");
		return SYS_DEVICE_ERROR;
	}
	if (!buff && buff_len > 0)
	{
		printf("para error.\n");
		return SYS_PARA_ERROR;
	}

	unsigned char *src_buff = buff;
	unsigned int send_len = buff_len;

	tran_packet_t m_packet;
	ack_packet_t a_packet;
	memset(&m_packet, 0, sizeof(tran_packet_t));
	memset(&a_packet, 0, sizeof(ack_packet_t));

	uint64_t time_s = get_tick_ms();

	m_packet.hid_ep_id = HID_END_POINT;
	m_packet.start_byte = TRAN_START_FRAME_HEDA;
	m_packet.tran_type = static_cast<unsigned char>(file_type & 0xff);
	m_packet.err_code = 0;
	m_packet.tran_index = 0;
	m_packet.end_byte = TRAN_START_FRAME_TAIL;

	while (send_len > 0)
	{
		memset(m_packet.tran_data, 0, sizeof(m_packet.tran_data));
		unsigned int chunk = (send_len >= READ_DATA_LEN) ? READ_DATA_LEN : send_len;
		memcpy(m_packet.tran_data, src_buff, chunk);
		send_len -= chunk;
		src_buff += chunk;

		if (send_len == 0)
		{
			m_packet.start_byte = TRAN_END_FRAME_HEDA;
			m_packet.end_byte = TRAN_END_FRAME_TAIL;
		}
		else
		{
			m_packet.start_byte = TRAN_START_FRAME_HEDA;
			m_packet.end_byte = TRAN_START_FRAME_TAIL;
		}

		m_packet.tran_data_len = chunk;
		m_packet.tran_index++;
		m_packet.crc8 = crc8_calc(reinterpret_cast<const unsigned char *>(&m_packet), CRC_CALC_LEN);

		int ret = send_packet_with_ack(hid_handle, &m_packet, &a_packet);
		if (ret != SYS_SUCCEED)
		{
			return ret;
		}
	}

	uint64_t time_e = get_tick_ms();
	printf("buff trans succeed, time=%llu ms.\n", static_cast<unsigned long long>(time_e - time_s));
	return SYS_SUCCEED;
}

int hid_write_file(hid_device *hid_handle, const char *full_path, const char *file_name, unsigned int file_type)
{
	if (!hid_handle)
	{
		printf("hid device error.\n");
		return SYS_DEVICE_ERROR;
	}
	if (!full_path || !file_name)
	{
		printf("para error.\n");
		return SYS_PARA_ERROR;
	}

	size_t name_len_sz = strlen(file_name);
	if (name_len_sz > READ_DATA_LEN)
	{
		printf("file_name too long.\n");
		return SYS_PARA_ERROR;
	}
	unsigned int name_len = static_cast<unsigned int>(name_len_sz);

	FILE *fp_png = fopen(full_path, "rb");
	if (fp_png == NULL)
	{
		printf("no file, %s\n", full_path);
		return SYS_NO_FILE;
	}

	if (fseek(fp_png, 0, SEEK_END) != 0)
	{
		fclose(fp_png);
		return SYS_FAILED;
	}
	long fsize_l = ftell(fp_png);
	if (fsize_l < 0 || fseek(fp_png, 0, SEEK_SET) != 0)
	{
		fclose(fp_png);
		return SYS_FAILED;
	}
	unsigned int file_size = static_cast<unsigned int>(fsize_l);
	unsigned int send_size = 0;

	tran_packet_t m_packet;
	ack_packet_t a_packet;
	memset(&m_packet, 0, sizeof(tran_packet_t));
	memset(&a_packet, 0, sizeof(ack_packet_t));

	uint64_t time_s = get_tick_ms();

	m_packet.hid_ep_id = HID_END_POINT;
	m_packet.start_byte = TRAN_START_FRAME_HEDA;
	m_packet.tran_type = static_cast<unsigned char>(file_type & 0xff);
	m_packet.err_code = 0;
	m_packet.tran_index = 0;
	m_packet.tran_data_len = name_len;
	memcpy(m_packet.tran_data, file_name, name_len);
	m_packet.crc8 = crc8_calc(reinterpret_cast<const unsigned char *>(&m_packet), CRC_CALC_LEN);
	m_packet.end_byte = TRAN_START_FRAME_TAIL;

	int ret = send_packet_with_ack(hid_handle, &m_packet, &a_packet);
	if (ret != SYS_SUCCEED)
	{
		fclose(fp_png);
		return ret;
	}

	while (!feof(fp_png))
	{
		memset(m_packet.tran_data, 0, sizeof(m_packet.tran_data));
		size_t nread = fread(m_packet.tran_data, 1, READ_DATA_LEN, fp_png);
		if (nread == 0 && ferror(fp_png))
		{
			fclose(fp_png);
			return SYS_FAILED;
		}
		if (nread == 0 && feof(fp_png))
		{
			break;
		}

		send_size += static_cast<unsigned int>(nread);

		if (nread == READ_DATA_LEN && send_size < file_size)
		{
			m_packet.start_byte = TRAN_START_FRAME_HEDA;
			m_packet.end_byte = TRAN_START_FRAME_TAIL;
		}
		else
		{
			m_packet.start_byte = TRAN_END_FRAME_HEDA;
			m_packet.end_byte = TRAN_END_FRAME_TAIL;
		}

		m_packet.tran_data_len = static_cast<unsigned int>(nread);
		m_packet.tran_index++;
		m_packet.crc8 = crc8_calc(reinterpret_cast<const unsigned char *>(&m_packet), CRC_CALC_LEN);

		ret = send_packet_with_ack(hid_handle, &m_packet, &a_packet);
		if (ret != SYS_SUCCEED)
		{
			fclose(fp_png);
			return ret;
		}
	}

	fclose(fp_png);

	uint64_t time_e = get_tick_ms();
	printf("file trans succeed, time=%llu ms.\n", static_cast<unsigned long long>(time_e - time_s));
	return SYS_SUCCEED;
}

int hmi_send_wifi_info(hid_device *hid_handle, const char *wifiname, const char *wifipasswd)
{
	if (!wifiname || !wifipasswd)
	{
		return -1;
	}

	size_t wifiname_len = strlen(wifiname);
	size_t wifipwd_len = strlen(wifipasswd);
	if (wifiname_len == 0 || wifipwd_len == 0)
	{
		return -1;
	}

	char control_buff[256] = {0};
	if (4 + wifiname_len + wifipwd_len > sizeof(control_buff))
	{
		printf("wifi credentials too long for control buffer.\n");
		return SYS_PARA_ERROR;
	}

	control_buff[0] = static_cast<char>((wifiname_len >> 0) & 0xff);
	control_buff[1] = static_cast<char>((wifiname_len >> 8) & 0xff);
	control_buff[2] = static_cast<char>((wifipwd_len >> 0) & 0xff);
	control_buff[3] = static_cast<char>((wifipwd_len >> 8) & 0xff);

	memcpy(&control_buff[4], wifiname, wifiname_len);
	memcpy(&control_buff[4 + wifiname_len], wifipasswd, wifipwd_len);

	return hid_io_control(hid_handle, CMD_WIFI_INFO, " ", control_buff, sizeof(control_buff));
}

int hmi_del_all_file(hid_device *hid_handle)
{
	char control_buff[256] = {0};

	// Preserved for firmware wire compatibility
	control_buff[0] = static_cast<char>((0xaa >> 0) & 0xff);
	control_buff[1] = static_cast<char>((0xbb >> 8) & 0xff);
	control_buff[2] = static_cast<char>((0xcc >> 0) & 0xff);
	control_buff[3] = static_cast<char>((0xdd >> 8) & 0xff);

	return hid_io_control(hid_handle, CMD_DELETE_FILE, " ", control_buff, sizeof(control_buff));
}

int hmi_update_obj_var(hid_device *hid_handle)
{
	unsigned int page_id = 0;
	unsigned int elem_id = 6;
	unsigned int data_type = HMI_OBJ_DATA_DEFAULT;
	unsigned int elem_data_len = 3;

	char control_buff[24] = {0};

	srand(static_cast<unsigned int>(time(NULL)));
	unsigned int var0 = static_cast<unsigned int>(rand() % 100);
	unsigned int var1 = static_cast<unsigned int>(rand() % 100);
	unsigned int var2 = static_cast<unsigned int>(rand() % 100);

	control_buff[0] = static_cast<char>((page_id >> 0) & 0xff);
	control_buff[1] = static_cast<char>((page_id >> 8) & 0xff);
	control_buff[2] = static_cast<char>((elem_id >> 0) & 0xff);
	control_buff[3] = static_cast<char>((elem_id >> 8) & 0xff);
	control_buff[4] = static_cast<char>((data_type >> 0) & 0xff);
	control_buff[5] = static_cast<char>((data_type >> 8) & 0xff);
	control_buff[6] = static_cast<char>((elem_data_len >> 0) & 0xff);
	control_buff[7] = static_cast<char>((elem_data_len >> 8) & 0xff);
	control_buff[8] = static_cast<char>((var0 >> 0) & 0xff);
	control_buff[9] = static_cast<char>((var0 >> 8) & 0xff);
	control_buff[10] = static_cast<char>((var1 >> 0) & 0xff);
	control_buff[11] = static_cast<char>((var1 >> 8) & 0xff);
	control_buff[12] = static_cast<char>((var2 >> 0) & 0xff);
	control_buff[13] = static_cast<char>((var2 >> 8) & 0xff);

	return hid_io_control(hid_handle, CMD_ELEM_UPDATE, " ", control_buff, sizeof(control_buff));
}

int hmi_update_obj_data(hid_device *hid_handle)
{
	unsigned int page_id = 0;
	unsigned int elem_id = 6;
	unsigned int data_type = HMI_OBJ_DATA_BUFF;
	unsigned int elem_data_len = 3;

	char control_buff[24] = {0};

	srand(static_cast<unsigned int>(time(NULL)));
	unsigned int var0 = static_cast<unsigned int>(rand() % 100);

	control_buff[0] = static_cast<char>((page_id >> 0) & 0xff);
	control_buff[1] = static_cast<char>((page_id >> 8) & 0xff);
	control_buff[2] = static_cast<char>((elem_id >> 0) & 0xff);
	control_buff[3] = static_cast<char>((elem_id >> 8) & 0xff);
	control_buff[4] = static_cast<char>((data_type >> 0) & 0xff);
	control_buff[5] = static_cast<char>((data_type >> 8) & 0xff);
	control_buff[6] = static_cast<char>((elem_data_len >> 0) & 0xff);
	control_buff[7] = static_cast<char>((elem_data_len >> 8) & 0xff);

	snprintf(control_buff + 8, sizeof(control_buff) - 8, "mem:%u%%", var0);
	return hid_io_control(hid_handle, CMD_ELEM_UPDATE, " ", control_buff, sizeof(control_buff));
}
