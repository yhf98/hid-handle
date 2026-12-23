#include <napi.h>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

#include "generic_hid.h"
#include "hidhandle.h"

using namespace Napi;

namespace
{
	template <size_t N>
	void copy_cstr(char (&dst)[N], const std::string &src)
	{
		if (N == 0)
		{
			return;
		}
		std::strncpy(dst, src.c_str(), N - 1);
		dst[N - 1] = '\0';
	}

	void append_utf8(std::string &out, uint32_t cp)
	{
		if (cp <= 0x7Fu)
		{
			out.push_back(static_cast<char>(cp));
		}
		else if (cp <= 0x7FFu)
		{
			out.push_back(static_cast<char>(0xC0u | (cp >> 6)));
			out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
		}
		else if (cp <= 0xFFFFu)
		{
			out.push_back(static_cast<char>(0xE0u | (cp >> 12)));
			out.push_back(static_cast<char>(0x80u | ((cp >> 6) & 0x3Fu)));
			out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
		}
		else if (cp <= 0x10FFFFu)
		{
			out.push_back(static_cast<char>(0xF0u | (cp >> 18)));
			out.push_back(static_cast<char>(0x80u | ((cp >> 12) & 0x3Fu)));
			out.push_back(static_cast<char>(0x80u | ((cp >> 6) & 0x3Fu)));
			out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
		}
	}

	std::string wchar_to_utf8(const wchar_t *wstr, size_t max_len)
	{
		std::string out;
		if (!wstr)
		{
			return out;
		}
		for (size_t i = 0; i < max_len && wstr[i] != L'\0'; ++i)
		{
			if constexpr (sizeof(wchar_t) == 2)
			{
				uint32_t unit = static_cast<uint16_t>(wstr[i]);
				if (unit >= 0xD800u && unit <= 0xDBFFu && (i + 1) < max_len)
				{
					uint32_t low = static_cast<uint16_t>(wstr[i + 1]);
					if (low >= 0xDC00u && low <= 0xDFFFu)
					{
						uint32_t cp = 0x10000u + (((unit - 0xD800u) << 10) | (low - 0xDC00u));
						append_utf8(out, cp);
						++i;
						continue;
					}
				}
				append_utf8(out, unit);
			}
			else
			{
				append_utf8(out, static_cast<uint32_t>(wstr[i]));
			}
		}
		return out;
	}

	int32_t get_int_prop(const Object &obj, const char *key, int32_t fallback = 0)
	{
		if (!obj.Has(key))
		{
			return fallback;
		}
		Value v = obj.Get(key);
		if (v.IsNumber())
		{
			return v.As<Number>().Int32Value();
		}
		return fallback;
	}

	std::string get_str_prop(const Object &obj, const char *key)
	{
		if (!obj.Has(key))
		{
			return {};
		}
		Value v = obj.Get(key);
		if (v.IsString())
		{
			return v.As<String>().Utf8Value();
		}
		return {};
	}

	bool parse_obj_attr_array(
		Env env,
		const Value &arrVal,
		std::vector<obj_attr_t> &out,
		std::string &err_msg)
	{
		if (!arrVal.IsArray())
		{
			err_msg = "Array expected";
			return false;
		}

		Array arr = arrVal.As<Array>();
		out.clear();
		out.reserve(arr.Length());

		for (uint32_t i = 0; i < arr.Length(); i++)
		{
			Value item = arr.Get(i);
			if (!item.IsObject() || item.IsArray() || item.IsNull())
			{
				err_msg = "Object expected at array index " + std::to_string(i);
				return false;
			}

			Object obj = item.As<Object>();
			obj_attr_t para;
			std::memset(&para, 0, sizeof(obj_attr_t));

			para.obj_id = static_cast<unsigned int>(get_int_prop(obj, "obj_id"));
			para.obj_type = static_cast<unsigned int>(get_int_prop(obj, "obj_type"));
			copy_cstr(para.obj_name, get_str_prop(obj, "obj_name"));
			copy_cstr(para.obj_wifi_name, get_str_prop(obj, "obj_wifi_name"));
			copy_cstr(para.obj_wifi_pass, get_str_prop(obj, "obj_wifi_pass"));

			para.obj_x = static_cast<unsigned int>(get_int_prop(obj, "obj_x"));
			para.obj_y = static_cast<unsigned int>(get_int_prop(obj, "obj_y"));
			para.obj_w = static_cast<unsigned int>(get_int_prop(obj, "obj_w"));
			para.obj_h = static_cast<unsigned int>(get_int_prop(obj, "obj_h"));

			para.obj_opa = static_cast<unsigned char>(get_int_prop(obj, "obj_opa"));
			para.obj_r = static_cast<unsigned char>(get_int_prop(obj, "obj_r"));
			para.obj_g = static_cast<unsigned char>(get_int_prop(obj, "obj_g"));
			para.obj_b = static_cast<unsigned char>(get_int_prop(obj, "obj_b"));

			para.obj_opa_2 = static_cast<unsigned char>(get_int_prop(obj, "obj_opa_2"));
			para.obj_r_2 = static_cast<unsigned char>(get_int_prop(obj, "obj_r_2"));
			para.obj_g_2 = static_cast<unsigned char>(get_int_prop(obj, "obj_g_2"));
			para.obj_b_2 = static_cast<unsigned char>(get_int_prop(obj, "obj_b_2"));

			para.obj_opa_3 = static_cast<unsigned char>(get_int_prop(obj, "obj_opa_3"));
			para.obj_r_3 = static_cast<unsigned char>(get_int_prop(obj, "obj_r_3"));
			para.obj_g_3 = static_cast<unsigned char>(get_int_prop(obj, "obj_g_3"));
			para.obj_b_3 = static_cast<unsigned char>(get_int_prop(obj, "obj_b_3"));

			copy_cstr(para.obj_font_name, get_str_prop(obj, "obj_font_name"));
			para.obj_font_size = static_cast<unsigned char>(get_int_prop(obj, "obj_font_size"));
			para.obj_font_r = static_cast<unsigned char>(get_int_prop(obj, "obj_font_r"));
			para.obj_font_g = static_cast<unsigned char>(get_int_prop(obj, "obj_font_g"));
			para.obj_font_b = static_cast<unsigned char>(get_int_prop(obj, "obj_font_b"));

			para.obj_val_flag = static_cast<unsigned int>(get_int_prop(obj, "obj_val_flag"));
			para.obj_is_stock = static_cast<unsigned int>(get_int_prop(obj, "obj_is_stock"));

			para.obj_rise_r = static_cast<unsigned int>(get_int_prop(obj, "obj_rise_r"));
			para.obj_rise_g = static_cast<unsigned int>(get_int_prop(obj, "obj_rise_g"));
			para.obj_rise_b = static_cast<unsigned int>(get_int_prop(obj, "obj_rise_b"));

			para.obj_fall_r = static_cast<unsigned int>(get_int_prop(obj, "obj_fall_r"));
			para.obj_fall_g = static_cast<unsigned int>(get_int_prop(obj, "obj_fall_g"));
			para.obj_fall_b = static_cast<unsigned int>(get_int_prop(obj, "obj_fall_b"));

			para.obj_range_min = static_cast<unsigned int>(get_int_prop(obj, "obj_range_min"));
			para.obj_range_max = static_cast<unsigned int>(get_int_prop(obj, "obj_range_max"));
			para.obj_angle_range = static_cast<unsigned int>(get_int_prop(obj, "obj_angle_range"));
			para.obj_rotation = static_cast<unsigned int>(get_int_prop(obj, "obj_rotation"));
			para.obj_width = static_cast<unsigned int>(get_int_prop(obj, "obj_width"));
			para.obj_progress_interval = static_cast<unsigned int>(get_int_prop(obj, "obj_progress_interval"));

			if (obj.Has("obj_progress_name"))
			{
				Value pnVal = obj.Get("obj_progress_name");
				if (pnVal.IsArray())
				{
					Array pnArr = pnVal.As<Array>();
					for (uint32_t j = 0; j < MAX_OBJ_PROGRESS_LEN && j < pnArr.Length(); j++)
					{
						Value elem = pnArr.Get(j);
						if (elem.IsString())
						{
							copy_cstr(para.obj_progress_name[j], elem.As<String>().Utf8Value());
						}
					}
				}
			}

			if (obj.Has("obj_rule_name"))
			{
				Value rnVal = obj.Get("obj_rule_name");
				if (rnVal.IsArray())
				{
					Array rnArr = rnVal.As<Array>();
					for (uint32_t j = 0; j < MAX_OBJ_RULES_LEN && j < rnArr.Length(); j++)
					{
						Value elem = rnArr.Get(j);
						if (elem.IsString())
						{
							copy_cstr(para.obj_rule_name[j], elem.As<String>().Utf8Value());
						}
					}
				}
			}

			para.obj_point_x_num = static_cast<unsigned int>(get_int_prop(obj, "obj_point_x_num"));
			para.obj_point_y_num = static_cast<unsigned int>(get_int_prop(obj, "obj_point_y_num"));
			para.obj_time = static_cast<unsigned int>(get_int_prop(obj, "obj_time"));

			if (obj.Has("obj_var"))
			{
				Value varVal = obj.Get("obj_var");
				if (varVal.IsArray())
				{
					Array varArr = varVal.As<Array>();
					for (uint32_t j = 0; j < MAX_OBJ_VAR_LEN && j < varArr.Length(); j++)
					{
						Value elem = varArr.Get(j);
						if (elem.IsNumber())
						{
							para.obj_var[j] = static_cast<unsigned int>(elem.As<Number>().Int32Value());
						}
					}
				}
			}

			para.obj_event = static_cast<unsigned int>(get_int_prop(obj, "obj_event"));
			para.obj_action = static_cast<unsigned int>(get_int_prop(obj, "obj_action"));

			copy_cstr(para.obj_data, get_str_prop(obj, "obj_data"));
			copy_cstr(para.obj_reserve, get_str_prop(obj, "obj_reserve"));
			copy_cstr(para.obj_url, get_str_prop(obj, "obj_url"));
			copy_cstr(para.obj_field, get_str_prop(obj, "obj_field"));
			copy_cstr(para.obj_align_reserve, get_str_prop(obj, "obj_align_reserve"));

			out.push_back(para);
		}

		(void)env;
		return true;
	}

	Promise reject_with_type_error(Env env, const std::string &msg)
	{
		Promise::Deferred deferred = Promise::Deferred::New(env);
		deferred.Reject(TypeError::New(env, msg).Value());
		return deferred.Promise();
	}

	class BatchUpdateWorker : public AsyncWorker
	{
	public:
		BatchUpdateWorker(Napi::Env env, std::vector<obj_attr_t> paras)
			: AsyncWorker(env),
			  deferred_(Promise::Deferred::New(env)),
			  paras_(std::move(paras)),
			  result_(-1) {}

		Promise GetPromise() { return deferred_.Promise(); }

		void Execute() override
		{
			result_ = hmi_batch_update_screen_data(paras_);
		}

		void OnOK() override
		{
			if (result_ == 0)
			{
				deferred_.Resolve(Number::New(Env(), result_));
			}
			else
			{
				deferred_.Reject(Error::New(Env(), "Data update error (code " + std::to_string(result_) + ")").Value());
			}
		}

		void OnError(const Error &e) override
		{
			deferred_.Reject(e.Value());
		}

	private:
		Promise::Deferred deferred_;
		std::vector<obj_attr_t> paras_;
		int result_;
	};

	class TestAsyncWorker : public AsyncWorker
	{
	public:
		explicit TestAsyncWorker(Napi::Env env)
			: AsyncWorker(env),
			  deferred_(Promise::Deferred::New(env)),
			  result_(-1) {}

		Promise GetPromise() { return deferred_.Promise(); }

		void Execute() override
		{
			result_ = async_test_handle();
		}

		void OnOK() override
		{
			if (result_ == 0)
			{
				deferred_.Resolve(String::New(Env(), "Async operation completed"));
			}
			else
			{
				deferred_.Reject(Error::New(Env(), "Async operation failed").Value());
			}
		}

		void OnError(const Error &e) override
		{
			deferred_.Reject(e.Value());
		}

	private:
		Promise::Deferred deferred_;
		int result_;
	};

	class WriteFileWorker : public AsyncWorker
	{
	public:
		WriteFileWorker(Napi::Env env, std::string full_path, std::string file_name, unsigned int file_type)
			: AsyncWorker(env),
			  deferred_(Promise::Deferred::New(env)),
			  full_path_(std::move(full_path)),
			  file_name_(std::move(file_name)),
			  file_type_(file_type),
			  result_(-1) {}

		Promise GetPromise() { return deferred_.Promise(); }

		void Execute() override
		{
			result_ = hid_write_file_handle(full_path_.c_str(), file_name_.c_str(), file_type_);
		}

		void OnOK() override
		{
			if (result_ == 0)
			{
				deferred_.Resolve(Number::New(Env(), result_));
			}
			else
			{
				deferred_.Reject(Error::New(Env(), "Write file error (code " + std::to_string(result_) + ")").Value());
			}
		}

		void OnError(const Error &e) override
		{
			deferred_.Reject(e.Value());
		}

	private:
		Promise::Deferred deferred_;
		std::string full_path_;
		std::string file_name_;
		unsigned int file_type_;
		int result_;
	};

	class SendWifiWorker : public AsyncWorker
	{
	public:
		SendWifiWorker(Napi::Env env, std::string wifi_name, std::string wifi_password)
			: AsyncWorker(env),
			  deferred_(Promise::Deferred::New(env)),
			  wifi_name_(std::move(wifi_name)),
			  wifi_password_(std::move(wifi_password)),
			  result_(-1) {}

		Promise GetPromise() { return deferred_.Promise(); }

		void Execute() override
		{
			result_ = hmi_send_wifi_info_handle(wifi_name_.c_str(), wifi_password_.c_str());
		}

		void OnOK() override
		{
			if (result_ == 0)
			{
				deferred_.Resolve(Number::New(Env(), result_));
			}
			else
			{
				deferred_.Reject(Error::New(Env(), "Send Wi-Fi info error (code " + std::to_string(result_) + ")").Value());
			}
		}

		void OnError(const Error &e) override
		{
			deferred_.Reject(e.Value());
		}

	private:
		Promise::Deferred deferred_;
		std::string wifi_name_;
		std::string wifi_password_;
		int result_;
	};

	void EnvCleanupHook(void * /*arg*/)
	{
		hidhandle_generic::CloseAllNativeDevices();
		hid_cleanup_all();
	}
} // namespace

Value HidWriteFileHandleJs(const CallbackInfo &info)
{
	Env env = info.Env();
	if (info.Length() < 3 || !info[0].IsString() || !info[1].IsString() || !info[2].IsNumber())
	{
		TypeError::New(env, "Expected (fullPath: string, fileName: string, fileType: number)").ThrowAsJavaScriptException();
		return env.Null();
	}

	std::string arg0 = info[0].As<String>().Utf8Value();
	std::string arg1 = info[1].As<String>().Utf8Value();
	unsigned int arg2 = static_cast<unsigned int>(info[2].As<Number>().Int32Value());

	const int res = hid_write_file_handle(arg0.c_str(), arg1.c_str(), arg2);
	return Number::New(env, res);
}

Value HidWriteBuffHandleJs(const CallbackInfo &info)
{
	Env env = info.Env();
	if (info.Length() < 3 || (!info[0].IsString() && !info[0].IsBuffer()) || !info[1].IsNumber() || !info[2].IsNumber())
	{
		TypeError::New(env, "Expected (buff: string | Buffer, length: number, fileType: number)").ThrowAsJavaScriptException();
		return env.Null();
	}

	int32_t req_len = info[1].As<Number>().Int32Value();
	if (req_len < 0)
	{
		TypeError::New(env, "Buffer length must be non-negative").ThrowAsJavaScriptException();
		return env.Null();
	}
	unsigned int file_type = static_cast<unsigned int>(info[2].As<Number>().Int32Value());

	if (info[0].IsBuffer())
	{
		Buffer<uint8_t> buf = info[0].As<Buffer<uint8_t>>();
		size_t clamped = static_cast<size_t>(req_len) < buf.Length() ? static_cast<size_t>(req_len) : buf.Length();
		const int res = hid_write_buff_handle(buf.Data(), static_cast<unsigned int>(clamped), file_type);
		return Number::New(env, res);
	}

	std::string str = info[0].As<String>().Utf8Value();
	size_t clamped = static_cast<size_t>(req_len) < str.size() ? static_cast<size_t>(req_len) : str.size();
	std::vector<unsigned char> bytes(str.begin(), str.begin() + static_cast<std::ptrdiff_t>(clamped));
	const int res = hid_write_buff_handle(bytes.empty() ? nullptr : bytes.data(), static_cast<unsigned int>(bytes.size()), file_type);
	return Number::New(env, res);
}

Value hidIOControlHandleJs(const CallbackInfo &info)
{
	Env env = info.Env();
	if (info.Length() < 4 || !info[0].IsNumber() || !info[1].IsString() || !info[2].IsString() || !info[3].IsNumber())
	{
		TypeError::New(env, "Expected (cmd: number, fileName: string, reserve: string, reserveLen: number)").ThrowAsJavaScriptException();
		return env.Null();
	}

	unsigned int arg0 = static_cast<unsigned int>(info[0].As<Number>().Int32Value());
	std::string arg1 = info[1].As<String>().Utf8Value();
	std::string arg2 = info[2].As<String>().Utf8Value();
	int32_t req_len = info[3].As<Number>().Int32Value();
	if (req_len < 0)
	{
		TypeError::New(env, "reserveLen must be non-negative").ThrowAsJavaScriptException();
		return env.Null();
	}

	size_t alloc_len = static_cast<size_t>(req_len) > arg2.size() ? static_cast<size_t>(req_len) : arg2.size();
	std::vector<char> cstr(alloc_len + 1, '\0');
	std::memcpy(cstr.data(), arg2.data(), arg2.size());

	const int res = hid_io_control_handle(arg0, arg1.c_str(), cstr.data(), static_cast<unsigned int>(req_len));
	return Number::New(env, res);
}

Value hmiSendWifiInfoHandleJs(const CallbackInfo &info)
{
	Env env = info.Env();
	if (info.Length() < 2 || !info[0].IsString() || !info[1].IsString())
	{
		TypeError::New(env, "Expected (wifiName: string, wifiPassword: string)").ThrowAsJavaScriptException();
		return env.Null();
	}

	std::string wifiName = info[0].As<String>().Utf8Value();
	std::string wifiPassword = info[1].As<String>().Utf8Value();

	const int res = hmi_send_wifi_info_handle(wifiName.c_str(), wifiPassword.c_str());
	return Number::New(env, res);
}

Value generateUIHandleJs(const CallbackInfo &info)
{
	Env env = info.Env();
	if (info.Length() < 4 || !info[0].IsArray() || !info[1].IsString() || !info[2].IsString() || !info[3].IsString())
	{
		TypeError::New(env, "Expected (elements: ObjAttr[], pkgPath: string, wifiName: string, wifiPwd: string)").ThrowAsJavaScriptException();
		return env.Null();
	}

	std::vector<obj_attr_t> vec_obj_attr_t;
	std::string err_msg;
	if (!parse_obj_attr_array(env, info[0], vec_obj_attr_t, err_msg))
	{
		TypeError::New(env, err_msg).ThrowAsJavaScriptException();
		return env.Null();
	}

	std::string pkgPath = info[1].As<String>().Utf8Value();
	std::string wifiName = info[2].As<String>().Utf8Value();
	std::string wifiPwd = info[3].As<String>().Utf8Value();

	const int res = generate_ui_handle(vec_obj_attr_t, pkgPath.c_str(), wifiName.c_str(), wifiPwd.c_str());
	return Number::New(env, res);
}

Value hmiPageUpdateElemVarHandleJs(const CallbackInfo &info)
{
	Env env = info.Env();

	unsigned int id = 0;
	obj_attr_t para;
	std::memset(&para, 0, sizeof(obj_attr_t));
	para.obj_id = 4;
	copy_cstr(para.obj_name, "label15");
	para.obj_type = 6;
	para.obj_x = 0;
	para.obj_y = 270;
	para.obj_w = 192;
	para.obj_h = 20;
	para.obj_opa = 255;
	para.obj_r = 255;
	para.obj_opa_2 = 255;
	para.obj_b_2 = 255;
	para.obj_font_g = 255;
	para.obj_range_max = 100;
	para.obj_angle_range = 360;
	para.obj_rotation = 90;
	para.obj_width = 20;
	para.obj_time = 1000;
	para.obj_var[0] = 10;
	copy_cstr(para.obj_data, "disk");
	copy_cstr(para.obj_reserve, "");

	const int res = hmi_page_update_elem_var_handle(id, para);
	return Number::New(env, res);
}

Value hmiUnpacketFileHandleJs(const CallbackInfo &info)
{
	Env env = info.Env();
	if (info.Length() < 2 || !info[0].IsString() || !info[1].IsString())
	{
		TypeError::New(env, "Expected (filepath: string, outPath: string)").ThrowAsJavaScriptException();
		return env.Null();
	}

	std::string filepath = info[0].As<String>().Utf8Value();
	std::string out_path = info[1].As<String>().Utf8Value();

	const int res = hmi_unpacket_file_handle(filepath.c_str(), out_path.c_str());
	return Number::New(env, res);
}

Value hmiUpdateObjVarHandleJs(const CallbackInfo &info)
{
	Env env = info.Env();
	const int res = hmi_update_obj_var_handle();
	return Number::New(env, res);
}

Value hmiUpdateScreenDataJs(const CallbackInfo &info)
{
	Env env = info.Env();
	if (info.Length() < 2 || !info[0].IsNumber() || !info[1].IsString())
	{
		TypeError::New(env, "Expected (elemId: number, data: string)").ThrowAsJavaScriptException();
		return env.Null();
	}

	unsigned int elem_id = static_cast<unsigned int>(info[0].As<Number>().Int32Value());
	std::string data = info[1].As<String>().Utf8Value();

	const int res = hmi_update_screen_data(elem_id, data.c_str());
	return Number::New(env, res);
}

Value hmiBatchUpdateScreenDataJs(const CallbackInfo &info)
{
	Env env = info.Env();
	if (info.Length() < 1)
	{
		TypeError::New(env, "Array expected").ThrowAsJavaScriptException();
		return env.Null();
	}

	std::vector<obj_attr_t> vec_obj_attr_t;
	std::string err_msg;
	if (!parse_obj_attr_array(env, info[0], vec_obj_attr_t, err_msg))
	{
		TypeError::New(env, err_msg).ThrowAsJavaScriptException();
		return env.Null();
	}

	const int res = hmi_batch_update_screen_data(vec_obj_attr_t);
	return Number::New(env, res);
}

Value hmiBatchUpdateScreenDataAsync(const CallbackInfo &info)
{
	Env env = info.Env();
	if (info.Length() < 1)
	{
		return reject_with_type_error(env, "Array expected");
	}

	std::vector<obj_attr_t> vec_obj_attr_t;
	std::string err_msg;
	if (!parse_obj_attr_array(env, info[0], vec_obj_attr_t, err_msg))
	{
		return reject_with_type_error(env, err_msg);
	}

	auto *worker = new BatchUpdateWorker(env, std::move(vec_obj_attr_t));
	Promise promise = worker->GetPromise();
	worker->Queue();
	return promise;
}

Value hmiCreateObjTestJs(const CallbackInfo &info)
{
	Env env = info.Env();
	const int res = hmi_create_obj_test_handle();
	return Number::New(env, res);
}

Value testHandleJs(const CallbackInfo &info)
{
	Env env = info.Env();
	const int res = test_handle();
	return Number::New(env, res);
}

Value TestAsync(const CallbackInfo &info)
{
	Env env = info.Env();
	auto *worker = new TestAsyncWorker(env);
	Promise promise = worker->GetPromise();
	worker->Queue();
	return promise;
}

Value HidWriteFileHandleAsync(const CallbackInfo &info)
{
	Env env = info.Env();
	if (info.Length() < 3 || !info[0].IsString() || !info[1].IsString() || !info[2].IsNumber())
	{
		return reject_with_type_error(env, "Expected (fullPath: string, fileName: string, fileType: number)");
	}

	std::string arg0 = info[0].As<String>().Utf8Value();
	std::string arg1 = info[1].As<String>().Utf8Value();
	unsigned int arg2 = static_cast<unsigned int>(info[2].As<Number>().Int32Value());

	auto *worker = new WriteFileWorker(env, std::move(arg0), std::move(arg1), arg2);
	Promise promise = worker->GetPromise();
	worker->Queue();
	return promise;
}

Value hmiSendWifiInfoHandleAsync(const CallbackInfo &info)
{
	Env env = info.Env();
	if (info.Length() < 2 || !info[0].IsString() || !info[1].IsString())
	{
		return reject_with_type_error(env, "Expected (wifiName: string, wifiPassword: string)");
	}

	std::string wifiName = info[0].As<String>().Utf8Value();
	std::string wifiPassword = info[1].As<String>().Utf8Value();

	auto *worker = new SendWifiWorker(env, std::move(wifiName), std::move(wifiPassword));
	Promise promise = worker->GetPromise();
	worker->Queue();
	return promise;
}

Value hidHandleInitJs(const CallbackInfo &info)
{
	Env env = info.Env();
	if (info.Length() >= 2 && !info[0].IsUndefined() && !info[1].IsUndefined())
	{
		if (!info[0].IsNumber() || !info[1].IsNumber())
		{
			TypeError::New(env, "Expected optional (vid: number, pid: number)").ThrowAsJavaScriptException();
			return env.Null();
		}
		int32_t vid = info[0].As<Number>().Int32Value();
		int32_t pid = info[1].As<Number>().Int32Value();
		if (vid < 0 || vid > 0xFFFF || pid < 0 || pid > 0xFFFF)
		{
			RangeError::New(env, "vid and pid must be in range 0x0000..0xFFFF").ThrowAsJavaScriptException();
			return env.Null();
		}
		const int res = hid_state_handle(static_cast<unsigned short>(vid), static_cast<unsigned short>(pid));
		return Number::New(env, res);
	}

	const int res = hid_state_handle();
	return Number::New(env, res);
}

Object CreateDeviceInfoObject(const Env &env, const device_info_t *info)
{
	Object obj = Object::New(env);
	constexpr size_t kMaxWchars = sizeof(info->manufact) / sizeof(info->manufact[0]);

	obj.Set("manufact", String::New(env, wchar_to_utf8(info->manufact, kMaxWchars)));
	obj.Set("product", String::New(env, wchar_to_utf8(info->product, kMaxWchars)));
	obj.Set("serial_num", String::New(env, wchar_to_utf8(info->serial_num, kMaxWchars)));
	obj.Set("indexed", String::New(env, wchar_to_utf8(info->indexed, kMaxWchars)));

	return obj;
}

Value getDeviceInfoJs(const CallbackInfo &info)
{
	Env env = info.Env();
	device_info_t device_info = get_hid_device_info();
	return CreateDeviceInfoObject(env, &device_info);
}

Value fotmatHandleInitJs(const CallbackInfo &info)
{
	Env env = info.Env();
	const int res = format_device_handle();
	return Number::New(env, res);
}

Value testFreshPicJs(const CallbackInfo &info)
{
	Env env = info.Env();
	const int res = hmi_progress_png_create_test();
	return Number::New(env, res);
}

Object Init(Env env, Object exports)
{
	auto *addon_data = new hidhandle_generic::AddonData();
	env.SetInstanceData(addon_data);
	napi_add_env_cleanup_hook(env, EnvCleanupHook, nullptr);

	// Universal cross-board multi-device HID API
	exports.Set("enumerateDevices", Function::New(env, hidhandle_generic::EnumerateDevicesJs));
	hidhandle_generic::NativeHidDevice::Init(env, exports, addon_data);

	// Legacy Sabbat HMI exports (preserved for 100% backwards compatibility)
	exports.Set("hid_write_file_handle", Function::New(env, HidWriteFileHandleJs));
	exports.Set("hid_write_buff_handle", Function::New(env, HidWriteBuffHandleJs));
	exports.Set("hid_io_control_handle", Function::New(env, hidIOControlHandleJs));
	exports.Set("hmi_send_wifi_info_handle", Function::New(env, hmiSendWifiInfoHandleJs));
	exports.Set("hmi_send_wifi_info_async_handle", Function::New(env, hmiSendWifiInfoHandleAsync));
	exports.Set("generate_ui_handle", Function::New(env, generateUIHandleJs));
	exports.Set("hmi_page_update_elem_var_handle", Function::New(env, hmiPageUpdateElemVarHandleJs));
	exports.Set("hmi_unpacket_file_handle", Function::New(env, hmiUnpacketFileHandleJs));
	exports.Set("hmi_update_obj_var_handle", Function::New(env, hmiUpdateObjVarHandleJs));
	exports.Set("hmi_update_screen_data", Function::New(env, hmiUpdateScreenDataJs));
	exports.Set("hmi_batch_update_screen_data", Function::New(env, hmiBatchUpdateScreenDataJs));
	exports.Set("hmi_create_obj_test_handle", Function::New(env, hmiCreateObjTestJs));
	exports.Set("test_handle", Function::New(env, testHandleJs));
	exports.Set("testAsync", Function::New(env, TestAsync));
	exports.Set("hid_write_file_async_handle", Function::New(env, HidWriteFileHandleAsync));
	exports.Set("hid_init_handle", Function::New(env, hidHandleInitJs));
	exports.Set("initHidHandle", Function::New(env, hidHandleInitJs));
	exports.Set("get_device_info", Function::New(env, getDeviceInfoJs));
	exports.Set("format_device_handle", Function::New(env, fotmatHandleInitJs));
	exports.Set("test_fresh_handle", Function::New(env, testFreshPicJs));
	exports.Set("update_screen_data_async", Function::New(env, hmiBatchUpdateScreenDataAsync));

	return exports;
}

NODE_API_MODULE(NODE_GYP_MODULE_NAME, Init)
