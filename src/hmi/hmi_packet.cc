#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include <hidapi.h>

#include "hmi_core.h"

#define RES_START_CODE  (0x0001c6d7u)
#define RES_END_CODE    (0x0002e8f9u)
#define FILE_START_CODE (0x0003A0A1u)
#define FILE_END_CODE   (0x0004A2A3u)

namespace
{
	constexpr unsigned int MAX_RESOURCE_FILE_SIZE = 128u * 1024u * 1024u; // 128 MiB safety cap

	bool is_safe_relative_name(const char *name)
	{
		if (!name || name[0] == '\0')
		{
			return false;
		}
		if (name[0] == '/' || name[0] == '\\')
		{
			return false;
		}
		if (strstr(name, "..") != NULL)
		{
			return false;
		}
		if (strchr(name, ':') != NULL)
		{
			return false;
		}
		return true;
	}

	int pack_single_file(
		FILE *fp_packet,
		const char *rootpath,
		const char *subdir,
		const char *rel_name,
		unsigned int obj_id)
	{
		char filename[1024] = {0};
		int n = snprintf(filename, sizeof(filename), "%s/%s/%s", rootpath, subdir, rel_name);
		if (n < 0 || static_cast<size_t>(n) >= sizeof(filename))
		{
			printf("resource path too long.\n");
			return -1;
		}

		FILE *fp = fopen(filename, "rb");
		if (!fp)
		{
			printf("file open error %s.\n", filename);
			return -1;
		}

		if (fseek(fp, 0L, SEEK_END) != 0)
		{
			fclose(fp);
			return -1;
		}
		long fsize_l = ftell(fp);
		if (fsize_l < 0 || static_cast<unsigned long>(fsize_l) > MAX_RESOURCE_FILE_SIZE || fseek(fp, 0L, SEEK_SET) != 0)
		{
			fclose(fp);
			return -1;
		}
		unsigned int file_size = static_cast<unsigned int>(fsize_l);

		char *p_buff = NULL;
		if (file_size > 0)
		{
			p_buff = (char *)malloc(file_size);
			if (!p_buff)
			{
				printf("malloc buff error: %s\n", filename);
				fclose(fp);
				return -1;
			}
			if (fread(p_buff, 1, file_size, fp) != file_size)
			{
				free(p_buff);
				fclose(fp);
				return -1;
			}
		}
		fclose(fp);

		unsigned int file_start_code = FILE_START_CODE;
		unsigned int file_end_code = FILE_END_CODE;
		unsigned int file_name_len = static_cast<unsigned int>(strlen(rel_name));

		fwrite(&file_start_code, sizeof(unsigned int), 1, fp_packet);
		fwrite(&obj_id, sizeof(unsigned int), 1, fp_packet);
		fwrite(&file_name_len, sizeof(unsigned int), 1, fp_packet);
		fwrite(rel_name, file_name_len, 1, fp_packet);
		fwrite(&file_size, sizeof(unsigned int), 1, fp_packet);
		if (file_size > 0)
		{
			fwrite(p_buff, file_size, 1, fp_packet);
		}
		fwrite(&file_end_code, sizeof(unsigned int), 1, fp_packet);

		free(p_buff);
		return 0;
	}

	int unpack_file_entries(FILE *fp_unpacket, const char *out_path, unsigned int count)
	{
		char file_name[1024] = {0};
		char file_temp[1024] = {0};

		for (unsigned int i = 0; i < count; i++)
		{
			unsigned int file_start_code = 0;
			unsigned int file_obj_id = 0;
			unsigned int file_name_len = 0;
			unsigned int file_size = 0;
			unsigned int file_end_code = 0;

			if (fread(&file_start_code, sizeof(unsigned int), 1, fp_unpacket) != 1 ||
				file_start_code != FILE_START_CODE)
			{
				printf("file start code error.\n");
				return -1;
			}

			if (fread(&file_obj_id, sizeof(unsigned int), 1, fp_unpacket) != 1 ||
				fread(&file_name_len, sizeof(unsigned int), 1, fp_unpacket) != 1)
			{
				printf("file header read error.\n");
				return -1;
			}

			if (file_name_len == 0 || file_name_len >= sizeof(file_temp))
			{
				printf("invalid file_name_len=%u.\n", file_name_len);
				return -1;
			}

			memset(file_temp, 0, sizeof(file_temp));
			if (fread(file_temp, 1, file_name_len, fp_unpacket) != file_name_len)
			{
				printf("file name read error.\n");
				return -1;
			}
			file_temp[file_name_len] = '\0';

			if (!is_safe_relative_name(file_temp))
			{
				printf("unsafe unpacked file name rejected: %s\n", file_temp);
				return -1;
			}

			if (fread(&file_size, sizeof(unsigned int), 1, fp_unpacket) != 1 ||
				file_size > MAX_RESOURCE_FILE_SIZE)
			{
				printf("invalid file_size=%u.\n", file_size);
				return -1;
			}

			char *file_buff = NULL;
			if (file_size > 0)
			{
				file_buff = (char *)malloc(file_size);
				if (!file_buff)
				{
					printf("file buff malloc error: %s\n", file_temp);
					return -1;
				}
				if (fread(file_buff, 1, file_size, fp_unpacket) != file_size)
				{
					printf("file data read error.\n");
					free(file_buff);
					return -1;
				}
			}

			if (fread(&file_end_code, sizeof(unsigned int), 1, fp_unpacket) != 1 ||
				file_end_code != FILE_END_CODE)
			{
				printf("file end code error.\n");
				free(file_buff);
				return -1;
			}

			int n = snprintf(file_name, sizeof(file_name), "%s/%s", out_path, file_temp);
			if (n < 0 || static_cast<size_t>(n) >= sizeof(file_name))
			{
				printf("output path too long.\n");
				free(file_buff);
				return -1;
			}

			FILE *fp_file = fopen(file_name, "wb");
			if (!fp_file)
			{
				printf("write file error %s.\n", file_name);
				free(file_buff);
				return -1;
			}

			if (file_size > 0 && fwrite(file_buff, 1, file_size, fp_file) != file_size)
			{
				fclose(fp_file);
				free(file_buff);
				return -1;
			}

			fclose(fp_file);
			free(file_buff);
		}

		return 0;
	}
} // namespace

int hmi_packet_file(hmi_page_t *page, const char *rootpath)
{
	if (page == NULL || rootpath == NULL)
	{
		printf("page invalid page.\n");
		return -1;
	}

	if (slist_isempty(page->page_elem_head))
	{
		printf("list empty.\n");
		return -1;
	}

	char hbin_path[1024] = {0};
	int path_len = snprintf(hbin_path, sizeof(hbin_path), "%s/hbin/hmi_res.hbin", rootpath);
	if (path_len < 0 || static_cast<size_t>(path_len) >= sizeof(hbin_path))
	{
		printf("hbin path too long.\n");
		return -1;
	}

	FILE *fp_packet = fopen(hbin_path, "wb+");
	if (!fp_packet)
	{
		printf("file open error: %s\n", hbin_path);
		return -1;
	}

	unsigned int start_code = RES_START_CODE;
	unsigned int end_code = RES_END_CODE;
	unsigned int obj_attr_size = static_cast<unsigned int>(sizeof(obj_attr_t));
	unsigned char obj_reserve[16] = {0};
	for (unsigned int i = 0; i < sizeof(obj_reserve); i++)
	{
		obj_reserve[i] = static_cast<unsigned char>(i);
	}

	unsigned int png_elem_num = 0;
	unsigned int jpg_elem_num = 0;
	unsigned int video_elem_num = 0;
	unsigned int music_elem_num = 0;
	unsigned int font_elem_num = 0;
	unsigned int progress_file_elem_num = 0;

	slist_t *node = NULL;
	slist_for_each(node, (page->page_elem_head))
	{
		hmi_element_t *elem = slist_entry(node, hmi_element_t, elem_l_tail);
		if (!elem)
		{
			continue;
		}
		switch (elem->elem_attr.obj_type)
		{
		case HMI_OBJ_TYPE_IMG:
			png_elem_num++;
			break;
		case HMI_OBJ_TYPE_BG_IMAGE:
			jpg_elem_num++;
			break;
		case HMI_OBJ_TYPE_BG_VIDEO:
			video_elem_num++;
			break;
		case HMI_OBJ_TYPE_BG_MUSIC:
			music_elem_num++;
			break;
		case HMI_OBJ_TYPE_PROGRESS_PNG:
			progress_file_elem_num += elem->elem_attr.obj_progress_interval;
			break;
		default:
			break;
		}
		if (strlen(elem->elem_attr.obj_font_name) > 0)
		{
			font_elem_num++;
		}
	}

	fwrite(&start_code, sizeof(unsigned int), 1, fp_packet);
	fwrite(&obj_attr_size, sizeof(unsigned int), 1, fp_packet);
	fwrite(&page->page_elem_num, sizeof(unsigned int), 1, fp_packet);
	fwrite(&png_elem_num, sizeof(unsigned int), 1, fp_packet);
	fwrite(&jpg_elem_num, sizeof(unsigned int), 1, fp_packet);
	fwrite(&video_elem_num, sizeof(unsigned int), 1, fp_packet);
	fwrite(&music_elem_num, sizeof(unsigned int), 1, fp_packet);
	fwrite(&font_elem_num, sizeof(unsigned int), 1, fp_packet);
	fwrite(&progress_file_elem_num, sizeof(unsigned int), 1, fp_packet);
	fwrite(obj_reserve, sizeof(obj_reserve), 1, fp_packet);

	const unsigned int media_types[] = {
		HMI_OBJ_TYPE_IMG,
		HMI_OBJ_TYPE_BG_IMAGE,
		HMI_OBJ_TYPE_BG_VIDEO,
		HMI_OBJ_TYPE_BG_MUSIC,
	};

	for (unsigned int target_type : media_types)
	{
		slist_for_each(node, (page->page_elem_head))
		{
			hmi_element_t *elem = slist_entry(node, hmi_element_t, elem_l_tail);
			if (elem && elem->elem_attr.obj_type == target_type)
			{
				if (pack_single_file(fp_packet, rootpath, "img", elem->elem_attr.obj_data, elem->elem_attr.obj_id) != 0)
				{
					break;
				}
			}
		}
	}

	slist_for_each(node, (page->page_elem_head))
	{
		hmi_element_t *elem = slist_entry(node, hmi_element_t, elem_l_tail);
		if (elem && elem->elem_attr.obj_type == HMI_OBJ_TYPE_PROGRESS_PNG)
		{
			unsigned int total = elem->elem_attr.obj_progress_interval;
			if (total > MAX_OBJ_PROGRESS_LEN)
			{
				total = MAX_OBJ_PROGRESS_LEN;
			}
			for (unsigned int i = 0; i < total; i++)
			{
				if (strlen(elem->elem_attr.obj_progress_name[i]) > 0)
				{
					if (pack_single_file(fp_packet, rootpath, "img", elem->elem_attr.obj_progress_name[i], elem->elem_attr.obj_id) != 0)
					{
						break;
					}
				}
			}
		}
	}

	slist_for_each(node, (page->page_elem_head))
	{
		hmi_element_t *elem = slist_entry(node, hmi_element_t, elem_l_tail);
		if (elem)
		{
			fwrite(&elem->elem_attr, sizeof(obj_attr_t), 1, fp_packet);
		}
	}

	fwrite(&end_code, sizeof(unsigned int), 1, fp_packet);
	fclose(fp_packet);
	printf("packet succeed.\n");
	return 0;
}

int hmi_unpacket_file(const char *filepath, const char *out_path)
{
	if (!filepath || !out_path)
	{
		printf("invalid parameter.\n");
		return -1;
	}

	FILE *fp_unpacket = fopen(filepath, "rb");
	if (!fp_unpacket)
	{
		printf("file open error.\n");
		return -1;
	}

	unsigned int start_code = 0;
	unsigned int obj_attr_size = 0;
	unsigned int page_elem_num = 0;
	unsigned int png_elem_num = 0;
	unsigned int jpg_elem_num = 0;
	unsigned int video_elem_num = 0;
	unsigned int music_elem_num = 0;
	unsigned int font_elem_num = 0;
	unsigned int progress_file_elem_num = 0;
	unsigned char obj_reserve[16] = {0};

	if (fread(&start_code, sizeof(unsigned int), 1, fp_unpacket) != 1 || start_code != RES_START_CODE)
	{
		printf("start code error.\n");
		fclose(fp_unpacket);
		return -1;
	}

	if (fread(&obj_attr_size, sizeof(unsigned int), 1, fp_unpacket) != 1 || obj_attr_size != sizeof(obj_attr_t))
	{
		printf("obj size error (file=%u, expected=%zu).\n", obj_attr_size, sizeof(obj_attr_t));
		fclose(fp_unpacket);
		return -1;
	}

	if (fread(&page_elem_num, sizeof(unsigned int), 1, fp_unpacket) != 1 ||
		fread(&png_elem_num, sizeof(unsigned int), 1, fp_unpacket) != 1 ||
		fread(&jpg_elem_num, sizeof(unsigned int), 1, fp_unpacket) != 1 ||
		fread(&video_elem_num, sizeof(unsigned int), 1, fp_unpacket) != 1 ||
		fread(&music_elem_num, sizeof(unsigned int), 1, fp_unpacket) != 1 ||
		fread(&font_elem_num, sizeof(unsigned int), 1, fp_unpacket) != 1 ||
		fread(&progress_file_elem_num, sizeof(unsigned int), 1, fp_unpacket) != 1 ||
		fread(obj_reserve, sizeof(obj_reserve), 1, fp_unpacket) != 1)
	{
		printf("header read error.\n");
		fclose(fp_unpacket);
		return -1;
	}

	const unsigned int counts[] = {
		png_elem_num,
		jpg_elem_num,
		video_elem_num,
		music_elem_num,
		font_elem_num,
		progress_file_elem_num,
	};

	for (unsigned int count : counts)
	{
		if (unpack_file_entries(fp_unpacket, out_path, count) != 0)
		{
			fclose(fp_unpacket);
			return -1;
		}
	}

	obj_attr_t elem_attr;
	for (unsigned int i = 0; i < page_elem_num; i++)
	{
		memset(&elem_attr, 0, sizeof(obj_attr_t));
		if (fread(&elem_attr, sizeof(obj_attr_t), 1, fp_unpacket) != 1)
		{
			printf("elem_attr read error at index %u.\n", i);
			fclose(fp_unpacket);
			return -1;
		}
	}

	unsigned int end_code = 0;
	if (fread(&end_code, sizeof(unsigned int), 1, fp_unpacket) != 1 || end_code != RES_END_CODE)
	{
		printf("end code error.\n");
		fclose(fp_unpacket);
		return -1;
	}

	fclose(fp_unpacket);
	printf("unpacket succeed.\n");
	return 0;
}
