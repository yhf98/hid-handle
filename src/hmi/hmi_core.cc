#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include <hidapi.h>
#include "hmi_core.h"

static hmi_page_t *page_head = NULL;
static hmi_page_t hmi_main_page;

hmi_element_t *Hmi_elem_create(obj_attr_t para)
{
	hmi_element_t *obj = (hmi_element_t *)malloc(sizeof(hmi_element_t));
	if (!obj)
	{
		printf("create error.\n");
		return NULL;
	}

	memset(obj, 0, sizeof(hmi_element_t));
	slist_init(&(obj->elem_l_tail));
	memcpy(&obj->elem_attr, &para, sizeof(obj_attr_t));

	return obj;
}

int Hmi_elem_del(hmi_element_t *obj)
{
	if (!obj)
	{
		printf("invalid para.\n");
		return -1;
	}

	free(obj);
	return 0;
}

int hmi_para_to_buff(obj_attr_t *para, char buff[], unsigned int *send_len)
{
	if (!para || !buff || !send_len)
	{
		return -1;
	}

	int i = 0;
	int len = 0;

	buff[len + 0] = (para->obj_id >> 0) & 0xff;
	buff[len + 1] = (para->obj_id >> 8) & 0xff;

	len += 2;
	buff[len + 0] = (para->obj_type >> 0) & 0xff;
	buff[len + 1] = (para->obj_type >> 8) & 0xff;

	len += 2;
	memcpy(&buff[len], para->obj_name, MAX_OBJ_NAME_LEN);

	len += MAX_OBJ_NAME_LEN;
	buff[len + 0] = (para->obj_x >> 0) & 0xff;
	buff[len + 1] = (para->obj_x >> 8) & 0xff;
	buff[len + 2] = (para->obj_y >> 0) & 0xff;
	buff[len + 3] = (para->obj_y >> 8) & 0xff;
	buff[len + 4] = (para->obj_w >> 0) & 0xff;
	buff[len + 5] = (para->obj_w >> 8) & 0xff;
	buff[len + 6] = (para->obj_h >> 0) & 0xff;
	buff[len + 7] = (para->obj_h >> 8) & 0xff;

	len += 8;
	buff[len + 0] = para->obj_opa;
	buff[len + 1] = para->obj_r;
	buff[len + 2] = para->obj_g;
	buff[len + 3] = para->obj_b;
	buff[len + 4] = para->obj_opa_2;
	buff[len + 5] = para->obj_r_2;
	buff[len + 6] = para->obj_g_2;
	buff[len + 7] = para->obj_b_2;
	buff[len + 8] = para->obj_font_size;
	buff[len + 9] = para->obj_font_r;
	buff[len + 10] = para->obj_font_g;
	buff[len + 11] = para->obj_font_b;

	len += 12;
	buff[len + 0] = (para->obj_range_min >> 0) & 0xff;
	buff[len + 1] = (para->obj_range_min >> 8) & 0xff;

	len += 2;
	buff[len + 0] = (para->obj_range_max >> 0) & 0xff;
	buff[len + 1] = (para->obj_range_max >> 8) & 0xff;

	len += 2;
	buff[len + 0] = (para->obj_angle_range >> 0) & 0xff;
	buff[len + 1] = (para->obj_angle_range >> 8) & 0xff;

	len += 2;
	buff[len + 0] = (para->obj_rotation >> 0) & 0xff;
	buff[len + 1] = (para->obj_rotation >> 8) & 0xff;

	len += 2;
	buff[len + 0] = (para->obj_width >> 0) & 0xff;
	buff[len + 1] = (para->obj_width >> 8) & 0xff;

	len += 2;
	buff[len + 0] = (para->obj_point_x_num >> 0) & 0xff;
	buff[len + 1] = (para->obj_point_x_num >> 8) & 0xff;

	len += 2;
	buff[len + 0] = (para->obj_point_y_num >> 0) & 0xff;
	buff[len + 1] = (para->obj_point_y_num >> 8) & 0xff;

	len += 2;
	buff[len + 0] = (para->obj_time >> 0) & 0xff;
	buff[len + 1] = (para->obj_time >> 8) & 0xff;

	for (i = 0; i < MAX_OBJ_VAR_LEN; i++)
	{
		len += 2;
		buff[len + 0] = (para->obj_var[i] >> 0) & 0xff;
		buff[len + 1] = (para->obj_var[i] >> 8) & 0xff;
	}

	len += 2;
	buff[len + 0] = (para->obj_event >> 0) & 0xff;
	buff[len + 1] = (para->obj_event >> 8) & 0xff;

	len += 2;
	buff[len + 0] = (para->obj_action >> 0) & 0xff;
	buff[len + 1] = (para->obj_action >> 8) & 0xff;

	len += 2;
	memcpy(&buff[len], para->obj_data, MAX_OBJ_DATA_LEN);

	len += MAX_OBJ_DATA_LEN;
	memcpy(&buff[len], para->obj_reserve, MAX_RESERVE_LEN);

	len += MAX_RESERVE_LEN;
	*send_len = (unsigned int)len;

	return 0;
}

int hmi_struct_size_info(void)
{
	printf("hmi_page_t size=%zu\n", sizeof(hmi_page_t));
	return 0;
}

int hmi_page_manage_init(void)
{
	page_head = (hmi_page_t *)malloc(sizeof(hmi_page_t));
	if (page_head == NULL)
	{
		printf("invalid elem head parameter.\n");
		return -1;
	}

	memset(page_head, 0, sizeof(hmi_page_t));
	page_head->page_id = 0xA000;
	page_head->page_num = 0;
	page_head->page_elem_head = (slist_t *)malloc(sizeof(slist_t));
	if (page_head->page_elem_head == NULL)
	{
		free(page_head);
		page_head = NULL;
		printf("invalid elem head parameter.\n");
		return -1;
	}

	slist_init(page_head->page_elem_head);
	return 0;
}

int hmi_page_init(hmi_page_t *page, unsigned int id)
{
	if (!page)
	{
		printf("invalid parameter.\n");
		return -1;
	}

	if (page->page_elem_head != NULL)
	{
		hmi_page_del_all_elem(page);
		hmi_page_free(page);
	}

	memset(page, 0, sizeof(hmi_page_t));

	page->page_id = id;
	page->page_elem_num = 0;

	page->page_elem_head = (slist_t *)malloc(sizeof(slist_t));
	if (page->page_elem_head == NULL)
	{
		printf("invalid elem head parameter.\n");
		return -1;
	}

	slist_init(page->page_elem_head);
	page_head = page;

	return 0;
}

int hmi_page_free(hmi_page_t *page)
{
	if (!page)
	{
		printf("invalid parameter.\n");
		return -1;
	}

	if (page->page_elem_head)
	{
		free(page->page_elem_head);
		page->page_elem_head = NULL;
	}

	return 0;
}

hmi_page_t *hmi_page_get_default(unsigned int id)
{
	(void)id;
	return page_head;
}

hmi_page_t *hmi_page_get_by_id(unsigned int id)
{
	(void)id;
	return NULL;
}

int hmi_page_add_elem(hmi_page_t *page, obj_attr_t para)
{
	if (page == NULL || page->page_elem_head == NULL)
	{
		printf("invalid page.\n");
		return -1;
	}

	if (page->page_elem_num >= MAX_PAGE_ELEM_NUM)
	{
		printf("Exceeded the maximum number of elements.\n");
		return -1;
	}

	hmi_element_t *elem_obj = Hmi_elem_create(para);
	if (elem_obj == NULL)
	{
		printf("elem create error.\n");
		return -1;
	}

	slist_add_tail(page->page_elem_head, &(elem_obj->elem_l_tail));
	page->page_elem_num++;

	return 0;
}

int hmi_page_del_elem(hmi_page_t *page, hmi_element_t *obj)
{
	int found = 0;
	slist_t *node = NULL;
	hmi_element_t *elem = NULL;

	if (page == NULL || page->page_elem_head == NULL)
	{
		printf("page invalid page.\n");
		return -1;
	}
	if (obj == NULL)
	{
		printf("obj invalid page.\n");
		return -1;
	}

	if (slist_isempty(page->page_elem_head))
	{
		printf("list empty.\n");
		return -1;
	}

	slist_for_each(node, (page->page_elem_head))
	{
		elem = slist_entry(node, hmi_element_t, elem_l_tail);
		if (elem == obj)
		{
			found = 1;
			break;
		}
	}

	if (found)
	{
		slist_remove(page->page_elem_head, &(obj->elem_l_tail));
		if (page->page_elem_num > 0)
		{
			page->page_elem_num--;
		}
		Hmi_elem_del(obj);
	}

	return 0;
}

hmi_element_t *hmi_page_get_elem_by_id(hmi_page_t *page, unsigned int elem_id)
{
	slist_t *node = NULL;
	hmi_element_t *elem = NULL;

	if (page == NULL)
	{
		printf("invalid page.\n");
		return NULL;
	}

	if (page->page_elem_head == NULL)
	{
		printf("invalid elem list tail para.\n");
		return NULL;
	}

	if (slist_isempty(page->page_elem_head))
	{
		printf("list empty.\n");
		return NULL;
	}

	slist_for_each(node, (page->page_elem_head))
	{
		elem = slist_entry(node, hmi_element_t, elem_l_tail);
		if (elem->elem_attr.obj_id == elem_id)
		{
			return elem;
		}
	}

	return NULL;
}

int hmi_page_trav_elem(hmi_page_t *page)
{
	slist_t *node = NULL;
	hmi_element_t *elem = NULL;

	if (page == NULL || page->page_elem_head == NULL)
	{
		printf("page invalid page.\n");
		return -1;
	}

	if (slist_isempty(page->page_elem_head))
	{
		printf("list empty.\n");
		return -1;
	}

	printf("num=%u\n", page->page_elem_num);

	slist_for_each(node, (page->page_elem_head))
	{
		elem = slist_entry(node, hmi_element_t, elem_l_tail);
		(void)elem;
	}

	return 0;
}

int hmi_page_del_all_elem(hmi_page_t *page)
{
	slist_t *node = NULL;
	slist_t *next = NULL;

	if (page == NULL || page->page_elem_head == NULL)
	{
		printf("page invalid page.\n");
		return -1;
	}

	if (slist_isempty(page->page_elem_head))
	{
		return 0;
	}

	slist_for_each_safe(node, next, page->page_elem_head)
	{
		hmi_element_t *elem = slist_entry(node, hmi_element_t, elem_l_tail);
		if (elem)
		{
			slist_remove(page->page_elem_head, &(elem->elem_l_tail));
			if (page->page_elem_num > 0)
			{
				page->page_elem_num--;
			}
			Hmi_elem_del(elem);
		}
	}

	return 0;
}

int hmi_page_update_elem_var(hmi_page_t *page, unsigned int id, obj_attr_t para)
{
	slist_t *node = NULL;

	if (page == NULL || page->page_elem_head == NULL)
	{
		printf("page invalid page.\n");
		return -1;
	}

	if (slist_isempty(page->page_elem_head))
	{
		printf("list empty.\n");
		return -1;
	}

	slist_for_each(node, (page->page_elem_head))
	{
		hmi_element_t *elem = slist_entry(node, hmi_element_t, elem_l_tail);
		if (elem && elem->elem_attr.obj_id == id)
		{
			memcpy(elem->elem_attr.obj_var, para.obj_var, sizeof(elem->elem_attr.obj_var));
		}
	}

	return 0;
}

int hmi_page_update_elem_data(hmi_page_t *page, unsigned int id, obj_attr_t para)
{
	slist_t *node = NULL;

	if (page == NULL || page->page_elem_head == NULL)
	{
		printf("page invalid page.\n");
		return -1;
	}

	if (slist_isempty(page->page_elem_head))
	{
		printf("list empty.\n");
		return -1;
	}

	slist_for_each(node, (page->page_elem_head))
	{
		hmi_element_t *elem = slist_entry(node, hmi_element_t, elem_l_tail);
		if (elem && elem->elem_attr.obj_id == id)
		{
			memcpy(elem->elem_attr.obj_data, para.obj_data, sizeof(elem->elem_attr.obj_data));
		}
	}

	return 0;
}

int hmi_init(void)
{
	return hmi_page_init(&hmi_main_page, 0x01);
}

int hmi_add_obj(hmi_page_t *page, obj_attr_t para)
{
	int ret = hmi_page_add_elem(page, para);
	if (ret < 0)
	{
		printf("add error\n");
		return -1;
	}

	return 0;
}

int hmi_del_obj(hmi_page_t *page, unsigned int obj_id)
{
	hmi_element_t *elem = hmi_page_get_elem_by_id(page, obj_id);
	if (!elem)
	{
		printf("no obj\n");
		return -1;
	}

	return hmi_page_del_elem(page, elem);
}

int hmi_config_wifi_info(const char *wifi_name, const char *wifi_pwd)
{
	obj_attr_t para;
	memset(&para, 0, sizeof(obj_attr_t));

	para.obj_id = 0;
	para.obj_type = HMI_OBJ_TYPE_WIFI_INFO;

	if (wifi_name)
	{
		snprintf(para.obj_wifi_name, sizeof(para.obj_wifi_name), "%s", wifi_name);
	}
	if (wifi_pwd)
	{
		snprintf(para.obj_wifi_pass, sizeof(para.obj_wifi_pass), "%s", wifi_pwd);
	}

	return hmi_add_obj(hmi_page_get_default(0), para);
}

static int hmi_laber_create_test(unsigned int id)
{
	obj_attr_t para;
	memset(&para, 0, sizeof(obj_attr_t));

	para.obj_id = id;
	para.obj_type = HMI_OBJ_TYPE_LABEL;
	snprintf(para.obj_name, sizeof(para.obj_name), "%s", "label");

	para.obj_x = 0;
	para.obj_y = 0;
	para.obj_w = 640;
	para.obj_h = 80;

	para.obj_opa = 0;
	para.obj_r = 0;
	para.obj_g = 0;
	para.obj_b = 255;

	para.obj_opa_2 = 255;
	para.obj_r_2 = 0;
	para.obj_g_2 = 0;
	para.obj_b_2 = 0;

	snprintf(para.obj_font_name, sizeof(para.obj_font_name), "%s", "aa.ttf");
	para.obj_font_size = 80;
	para.obj_font_r = 0;
	para.obj_font_g = 255;
	para.obj_font_b = 0;

	para.obj_time = 1000;
	para.obj_point_x_num = 20;
	para.obj_point_y_num = 5;
	para.obj_range_min = 0;
	para.obj_range_max = 100000;
	para.obj_event = HMI_OBJ_EVENT_DEFAULT;
	para.obj_action = 0;

	snprintf(para.obj_data, sizeof(para.obj_data), "%s", "label test");
	return hmi_add_obj(hmi_page_get_default(0), para);
}

static int hmi_img_create_test(unsigned int id)
{
	obj_attr_t para;
	memset(&para, 0, sizeof(obj_attr_t));

	para.obj_id = id;
	para.obj_type = HMI_OBJ_TYPE_IMG;
	para.obj_x = 160;
	para.obj_y = 0;
	para.obj_w = 320;
	para.obj_h = 320;
	para.obj_b = 255;
	para.obj_b_2 = 255;
	para.obj_time = 1000;
	para.obj_event = HMI_OBJ_EVENT_DEFAULT;
	snprintf(para.obj_data, sizeof(para.obj_data), "%s", "menu_4.png");

	return hmi_add_obj(hmi_page_get_default(0), para);
}

static int hmi_chart_line_create_test(unsigned int id, unsigned int x_pos)
{
	obj_attr_t para;
	memset(&para, 0, sizeof(obj_attr_t));

	para.obj_id = id;
	para.obj_type = HMI_OBJ_TYPE_BROKEN;
	snprintf(para.obj_name, sizeof(para.obj_name), "%s", "chart line");

	para.obj_x = x_pos;
	para.obj_y = 0;
	para.obj_w = 320;
	para.obj_h = 320;

	para.obj_opa = 0;
	para.obj_b = 255;
	para.obj_opa_2 = 255;
	para.obj_b_2 = 255;

	para.obj_font_size = 20;
	para.obj_font_g = 255;

	para.obj_rise_r = 255;
	para.obj_fall_g = 255;

	para.obj_time = 1000;
	para.obj_point_x_num = 5;
	para.obj_point_y_num = 5;
	para.obj_range_min = 0;
	para.obj_range_max = 10;
	para.obj_event = HMI_OBJ_EVENT_URL_DATA;

	snprintf(para.obj_url, sizeof(para.obj_url), "%s", "https://example.invalid/stock");
	snprintf(para.obj_field, sizeof(para.obj_field), "%s", "increase");

	return hmi_add_obj(hmi_page_get_default(0), para);
}

static int hmi_bgvideo_create_test(unsigned int id)
{
	obj_attr_t para;
	memset(&para, 0, sizeof(obj_attr_t));

	para.obj_id = id;
	para.obj_type = HMI_OBJ_TYPE_BG_VIDEO;
	para.obj_x = 640;
	para.obj_y = 0;
	para.obj_w = 320;
	para.obj_h = 320;
	snprintf(para.obj_data, sizeof(para.obj_data), "%s", "00.mp4");

	return hmi_add_obj(hmi_page_get_default(0), para);
}

int hmi_create_obj_test(void)
{
	hmi_config_wifi_info("example-wifi", "example-password");
	hmi_laber_create_test(1);
	hmi_img_create_test(2);
	hmi_chart_line_create_test(3, 0);
	hmi_chart_line_create_test(9, 320);
	hmi_bgvideo_create_test(8);
	return 0;
}

int hmi_delete_obj(unsigned int id)
{
	(void)id;
	return 0;
}
