#include "generic_hid.h"

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <vector>

namespace hidhandle_generic
{

namespace
{
	constexpr size_t kMinReadLen = 1;
	constexpr size_t kMaxReadLen = 65536;
	constexpr size_t kDefaultReadLen = 64;
	constexpr int kDefaultTimeoutMs = 1000;
	constexpr size_t kInfoStringWchars = 256;

	std::mutex g_hid_init_mutex;
	bool g_generic_hid_inited = false;

	std::mutex g_registry_mutex;
	std::vector<std::weak_ptr<DeviceHandleState>> g_active_handles;

	bool ensure_hid_init()
	{
		std::lock_guard<std::mutex> lock(g_hid_init_mutex);
		if (!g_generic_hid_inited)
		{
			if (hid_init() != 0)
			{
				return false;
			}
			g_generic_hid_inited = true;
		}
		return true;
	}

	void register_handle_state(const std::shared_ptr<DeviceHandleState> &state)
	{
		std::lock_guard<std::mutex> lock(g_registry_mutex);
		// Prune expired entries opportunistically
		g_active_handles.erase(
			std::remove_if(
				g_active_handles.begin(),
				g_active_handles.end(),
				[](const std::weak_ptr<DeviceHandleState> &wp) { return wp.expired(); }),
			g_active_handles.end());
		g_active_handles.push_back(state);
	}

	void close_handle_state(const std::shared_ptr<DeviceHandleState> &state)
	{
		if (!state)
		{
			return;
		}
		std::lock_guard<std::mutex> lock(state->mu);
		if (state->handle != nullptr)
		{
			hid_close(state->handle);
			state->handle = nullptr;
		}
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

	std::string format_hid_error(hid_device *dev, const std::string &prefix)
	{
		const wchar_t *werr = hid_error(dev);
		if (werr != nullptr && werr[0] != L'\0')
		{
			std::string detail = wchar_to_utf8(werr, 512);
			if (!detail.empty())
			{
				return prefix + ": " + detail;
			}
		}
		return prefix;
	}

	bool extract_uint8_bytes(const Napi::Value &val, std::vector<uint8_t> &out, std::string &err_msg)
	{
		if (val.IsBuffer())
		{
			Napi::Buffer<uint8_t> buf = val.As<Napi::Buffer<uint8_t>>();
			out.assign(buf.Data(), buf.Data() + buf.Length());
			return true;
		}
		if (val.IsTypedArray())
		{
			Napi::TypedArray ta = val.As<Napi::TypedArray>();
			if (ta.TypedArrayType() == napi_uint8_array || ta.TypedArrayType() == napi_uint8_clamped_array)
			{
				Napi::Uint8Array u8 = val.As<Napi::Uint8Array>();
				const uint8_t *ptr = u8.Data();
				out.assign(ptr, ptr + u8.ElementLength());
				return true;
			}
		}
		err_msg = "Expected Buffer or Uint8Array";
		return false;
	}

	size_t clamp_length(int64_t raw)
	{
		if (raw < static_cast<int64_t>(kMinReadLen))
		{
			return kMinReadLen;
		}
		if (raw > static_cast<int64_t>(kMaxReadLen))
		{
			return kMaxReadLen;
		}
		return static_cast<size_t>(raw);
	}

	Napi::Promise reject_error(Napi::Env env, Napi::Error err)
	{
		Napi::Promise::Deferred deferred = Napi::Promise::Deferred::New(env);
		deferred.Reject(err.Value());
		return deferred.Promise();
	}

	class GenericWriteWorker : public Napi::AsyncWorker
	{
	public:
		GenericWriteWorker(
			Napi::Env env,
			std::shared_ptr<DeviceHandleState> state,
			std::vector<uint8_t> payload)
			: Napi::AsyncWorker(env),
			  deferred_(Napi::Promise::Deferred::New(env)),
			  state_(std::move(state)),
			  payload_(std::move(payload)),
			  bytes_written_(-1) {}

		Napi::Promise GetPromise() { return deferred_.Promise(); }

		void Execute() override
		{
			if (!state_)
			{
				SetError("HID device is closed");
				return;
			}
			std::lock_guard<std::mutex> lock(state_->mu);
			if (state_->handle == nullptr)
			{
				SetError("HID device is closed");
				return;
			}
			bytes_written_ = hid_write(state_->handle, payload_.data(), payload_.size());
			if (bytes_written_ < 0)
			{
				SetError(format_hid_error(state_->handle, "HID write failed"));
			}
		}

		void OnOK() override
		{
			deferred_.Resolve(Napi::Number::New(Env(), bytes_written_));
		}

		void OnError(const Napi::Error &e) override
		{
			deferred_.Reject(e.Value());
		}

	private:
		Napi::Promise::Deferred deferred_;
		std::shared_ptr<DeviceHandleState> state_;
		std::vector<uint8_t> payload_;
		int bytes_written_;
	};

	class GenericReadWorker : public Napi::AsyncWorker
	{
	public:
		GenericReadWorker(
			Napi::Env env,
			std::shared_ptr<DeviceHandleState> state,
			size_t max_len,
			int timeout_ms)
			: Napi::AsyncWorker(env),
			  deferred_(Napi::Promise::Deferred::New(env)),
			  state_(std::move(state)),
			  buf_(max_len, 0),
			  timeout_ms_(timeout_ms),
			  bytes_read_(0) {}

		Napi::Promise GetPromise() { return deferred_.Promise(); }

		void Execute() override
		{
			if (!state_)
			{
				SetError("HID device is closed");
				return;
			}
			std::lock_guard<std::mutex> lock(state_->mu);
			if (state_->handle == nullptr)
			{
				SetError("HID device is closed");
				return;
			}
			bytes_read_ = hid_read_timeout(state_->handle, buf_.data(), buf_.size(), timeout_ms_);
			if (bytes_read_ < 0)
			{
				SetError(format_hid_error(state_->handle, "HID read failed"));
			}
		}

		void OnOK() override
		{
			if (bytes_read_ <= 0)
			{
				deferred_.Resolve(Napi::Buffer<uint8_t>::New(Env(), 0));
			}
			else
			{
				deferred_.Resolve(
					Napi::Buffer<uint8_t>::Copy(Env(), buf_.data(), static_cast<size_t>(bytes_read_)));
			}
		}

		void OnError(const Napi::Error &e) override
		{
			deferred_.Reject(e.Value());
		}

	private:
		Napi::Promise::Deferred deferred_;
		std::shared_ptr<DeviceHandleState> state_;
		std::vector<uint8_t> buf_;
		int timeout_ms_;
		int bytes_read_;
	};
} // namespace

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

std::wstring utf8_to_wstring(const std::string &utf8)
{
	std::wstring out;
	size_t i = 0;
	const size_t n = utf8.size();
	while (i < n)
	{
		uint32_t cp = 0;
		uint8_t c = static_cast<uint8_t>(utf8[i]);
		if ((c & 0x80u) == 0)
		{
			cp = c;
			i += 1;
		}
		else if ((c & 0xE0u) == 0xC0u && i + 1 < n)
		{
			cp = ((c & 0x1Fu) << 6) | (static_cast<uint8_t>(utf8[i + 1]) & 0x3Fu);
			i += 2;
		}
		else if ((c & 0xF0u) == 0xE0u && i + 2 < n)
		{
			cp = ((c & 0x0Fu) << 12) |
				 ((static_cast<uint8_t>(utf8[i + 1]) & 0x3Fu) << 6) |
				 (static_cast<uint8_t>(utf8[i + 2]) & 0x3Fu);
			i += 3;
		}
		else if ((c & 0xF8u) == 0xF0u && i + 3 < n)
		{
			cp = ((c & 0x07u) << 18) |
				 ((static_cast<uint8_t>(utf8[i + 1]) & 0x3Fu) << 12) |
				 ((static_cast<uint8_t>(utf8[i + 2]) & 0x3Fu) << 6) |
				 (static_cast<uint8_t>(utf8[i + 3]) & 0x3Fu);
			i += 4;
		}
		else
		{
			cp = 0xFFFDu;
			i += 1;
		}

		if constexpr (sizeof(wchar_t) == 2)
		{
			if (cp <= 0xFFFFu)
			{
				out.push_back(static_cast<wchar_t>(cp));
			}
			else if (cp <= 0x10FFFFu)
			{
				uint32_t adj = cp - 0x10000u;
				out.push_back(static_cast<wchar_t>(0xD800u | (adj >> 10)));
				out.push_back(static_cast<wchar_t>(0xDC00u | (adj & 0x3FFu)));
			}
		}
		else
		{
			out.push_back(static_cast<wchar_t>(cp));
		}
	}
	return out;
}

void CloseAllNativeDevices()
{
	std::vector<std::shared_ptr<DeviceHandleState>> to_close;
	{
		std::lock_guard<std::mutex> lock(g_registry_mutex);
		for (auto &wp : g_active_handles)
		{
			if (auto sp = wp.lock())
			{
				to_close.push_back(std::move(sp));
			}
		}
		g_active_handles.clear();
	}
	for (auto &sp : to_close)
	{
		close_handle_state(sp);
	}
	std::lock_guard<std::mutex> lock(g_hid_init_mutex);
	g_generic_hid_inited = false;
}

Napi::Value EnumerateDevicesJs(const Napi::CallbackInfo &info)
{
	Napi::Env env = info.Env();
	unsigned short vid = 0;
	unsigned short pid = 0;

	if (info.Length() >= 1 && !info[0].IsUndefined() && !info[0].IsNull())
	{
		if (!info[0].IsNumber())
		{
			Napi::TypeError::New(env, "vendorId must be a number").ThrowAsJavaScriptException();
			return env.Null();
		}
		int32_t raw_vid = info[0].As<Napi::Number>().Int32Value();
		if (raw_vid < 0 || raw_vid > 0xFFFF)
		{
			Napi::RangeError::New(env, "vendorId must be in range 0x0000..0xFFFF").ThrowAsJavaScriptException();
			return env.Null();
		}
		vid = static_cast<unsigned short>(raw_vid);
	}

	if (info.Length() >= 2 && !info[1].IsUndefined() && !info[1].IsNull())
	{
		if (!info[1].IsNumber())
		{
			Napi::TypeError::New(env, "productId must be a number").ThrowAsJavaScriptException();
			return env.Null();
		}
		int32_t raw_pid = info[1].As<Napi::Number>().Int32Value();
		if (raw_pid < 0 || raw_pid > 0xFFFF)
		{
			Napi::RangeError::New(env, "productId must be in range 0x0000..0xFFFF").ThrowAsJavaScriptException();
			return env.Null();
		}
		pid = static_cast<unsigned short>(raw_pid);
	}

	if (!ensure_hid_init())
	{
		Napi::Error::New(env, "Failed to initialize hidapi").ThrowAsJavaScriptException();
		return env.Null();
	}

	struct hid_device_info *devs = hid_enumerate(vid, pid);
	Napi::Array result = Napi::Array::New(env);
	uint32_t idx = 0;

	for (struct hid_device_info *cur = devs; cur != nullptr; cur = cur->next)
	{
		Napi::Object item = Napi::Object::New(env);
		item.Set("path", Napi::String::New(env, cur->path ? cur->path : ""));
		item.Set("vendorId", Napi::Number::New(env, cur->vendor_id));
		item.Set("productId", Napi::Number::New(env, cur->product_id));
		item.Set("serialNumber", Napi::String::New(env, wchar_to_utf8(cur->serial_number, 512)));
		item.Set("releaseNumber", Napi::Number::New(env, cur->release_number));
		item.Set("manufacturer", Napi::String::New(env, wchar_to_utf8(cur->manufacturer_string, 512)));
		item.Set("product", Napi::String::New(env, wchar_to_utf8(cur->product_string, 512)));
		item.Set("usagePage", Napi::Number::New(env, cur->usage_page));
		item.Set("usage", Napi::Number::New(env, cur->usage));
		item.Set("interfaceNumber", Napi::Number::New(env, cur->interface_number));
		result.Set(idx++, item);
	}

	if (devs != nullptr)
	{
		hid_free_enumeration(devs);
	}

	return result;
}

Napi::Function NativeHidDevice::Init(Napi::Env env, Napi::Object exports, AddonData *addon_data)
{
	Napi::Function func = DefineClass(
		env,
		"NativeHidDevice",
		{
			StaticMethod("openByPath", &NativeHidDevice::OpenByPath),
			StaticMethod("open", &NativeHidDevice::Open),
			InstanceMethod("isOpen", &NativeHidDevice::IsOpen),
			InstanceMethod("close", &NativeHidDevice::Close),
			InstanceMethod("write", &NativeHidDevice::Write),
			InstanceMethod("writeAsync", &NativeHidDevice::WriteAsync),
			InstanceMethod("read", &NativeHidDevice::Read),
			InstanceMethod("readAsync", &NativeHidDevice::ReadAsync),
			InstanceMethod("sendFeatureReport", &NativeHidDevice::SendFeatureReport),
			InstanceMethod("getFeatureReport", &NativeHidDevice::GetFeatureReport),
			InstanceMethod("setNonBlocking", &NativeHidDevice::SetNonBlocking),
			InstanceMethod("getDeviceInfo", &NativeHidDevice::GetDeviceInfo),
			InstanceMethod("getReportDescriptor", &NativeHidDevice::GetReportDescriptor),
		});

	addon_data->nativeHidCtor = Napi::Persistent(func);
	exports.Set("NativeHidDevice", func);
	return func;
}

NativeHidDevice::NativeHidDevice(const Napi::CallbackInfo &info)
	: Napi::ObjectWrap<NativeHidDevice>(info)
{
	Napi::Env env = info.Env();
	if (info.Length() < 1 || !info[0].IsExternal())
	{
		Napi::TypeError::New(
			env,
			"NativeHidDevice cannot be constructed directly; use NativeHidDevice.open() or NativeHidDevice.openByPath()")
			.ThrowAsJavaScriptException();
		return;
	}
	auto *state_ptr = info[0].As<Napi::External<std::shared_ptr<DeviceHandleState>>>().Data();
	if (!state_ptr || !(*state_ptr))
	{
		Napi::Error::New(env, "Invalid internal HID device handle").ThrowAsJavaScriptException();
		return;
	}
	state_ = *state_ptr;
}

NativeHidDevice::~NativeHidDevice()
{
	close_handle_state(state_);
}

Napi::Value NativeHidDevice::OpenByPath(const Napi::CallbackInfo &info)
{
	Napi::Env env = info.Env();
	if (info.Length() < 1 || !info[0].IsString())
	{
		Napi::TypeError::New(env, "path must be a non-empty string").ThrowAsJavaScriptException();
		return env.Null();
	}

	std::string path = info[0].As<Napi::String>().Utf8Value();
	if (path.empty())
	{
		Napi::TypeError::New(env, "path must be a non-empty string").ThrowAsJavaScriptException();
		return env.Null();
	}

	if (!ensure_hid_init())
	{
		Napi::Error::New(env, "Failed to initialize hidapi").ThrowAsJavaScriptException();
		return env.Null();
	}

	hid_device *handle = hid_open_path(path.c_str());
	if (handle == nullptr)
	{
		Napi::Error::New(env, format_hid_error(nullptr, "Failed to open HID device at path '" + path + "'"))
			.ThrowAsJavaScriptException();
		return env.Null();
	}

	auto state = std::make_shared<DeviceHandleState>();
	state->handle = handle;
	register_handle_state(state);

	auto *addon_data = env.GetInstanceData<AddonData>();
	if (!addon_data || addon_data->nativeHidCtor.IsEmpty())
	{
		close_handle_state(state);
		Napi::Error::New(env, "NativeHidDevice constructor is not initialized").ThrowAsJavaScriptException();
		return env.Null();
	}

	return addon_data->nativeHidCtor.New({Napi::External<std::shared_ptr<DeviceHandleState>>::New(env, &state)});
}

Napi::Value NativeHidDevice::Open(const Napi::CallbackInfo &info)
{
	Napi::Env env = info.Env();
	if (info.Length() < 2 || !info[0].IsNumber() || !info[1].IsNumber())
	{
		Napi::TypeError::New(env, "Expected (vendorId: number, productId: number, serialNumber?: string)")
			.ThrowAsJavaScriptException();
		return env.Null();
	}

	int32_t raw_vid = info[0].As<Napi::Number>().Int32Value();
	int32_t raw_pid = info[1].As<Napi::Number>().Int32Value();
	if (raw_vid <= 0 || raw_vid > 0xFFFF || raw_pid <= 0 || raw_pid > 0xFFFF)
	{
		Napi::RangeError::New(env, "vendorId and productId must be in range 0x0001..0xFFFF (wildcard 0 is disallowed)")
			.ThrowAsJavaScriptException();
		return env.Null();
	}

	std::wstring serial_wide;
	const wchar_t *serial_ptr = nullptr;
	if (info.Length() >= 3 && !info[2].IsUndefined() && !info[2].IsNull())
	{
		if (!info[2].IsString())
		{
			Napi::TypeError::New(env, "serialNumber must be a string").ThrowAsJavaScriptException();
			return env.Null();
		}
		std::string serial_utf8 = info[2].As<Napi::String>().Utf8Value();
		if (!serial_utf8.empty())
		{
			serial_wide = utf8_to_wstring(serial_utf8);
			serial_ptr = serial_wide.c_str();
		}
	}

	if (!ensure_hid_init())
	{
		Napi::Error::New(env, "Failed to initialize hidapi").ThrowAsJavaScriptException();
		return env.Null();
	}

	hid_device *handle = hid_open(
		static_cast<unsigned short>(raw_vid),
		static_cast<unsigned short>(raw_pid),
		serial_ptr);
	if (handle == nullptr)
	{
		char hex_buf[64];
		std::snprintf(hex_buf, sizeof(hex_buf), "0x%04x:0x%04x", raw_vid, raw_pid);
		Napi::Error::New(env, format_hid_error(nullptr, std::string("Failed to open HID device ") + hex_buf))
			.ThrowAsJavaScriptException();
		return env.Null();
	}

	auto state = std::make_shared<DeviceHandleState>();
	state->handle = handle;
	register_handle_state(state);

	auto *addon_data = env.GetInstanceData<AddonData>();
	if (!addon_data || addon_data->nativeHidCtor.IsEmpty())
	{
		close_handle_state(state);
		Napi::Error::New(env, "NativeHidDevice constructor is not initialized").ThrowAsJavaScriptException();
		return env.Null();
	}

	return addon_data->nativeHidCtor.New({Napi::External<std::shared_ptr<DeviceHandleState>>::New(env, &state)});
}

Napi::Value NativeHidDevice::IsOpen(const Napi::CallbackInfo &info)
{
	Napi::Env env = info.Env();
	if (!state_)
	{
		return Napi::Boolean::New(env, false);
	}
	std::lock_guard<std::mutex> lock(state_->mu);
	return Napi::Boolean::New(env, state_->handle != nullptr);
}

Napi::Value NativeHidDevice::Close(const Napi::CallbackInfo &info)
{
	close_handle_state(state_);
	return info.Env().Undefined();
}

Napi::Value NativeHidDevice::Write(const Napi::CallbackInfo &info)
{
	Napi::Env env = info.Env();
	if (info.Length() < 1)
	{
		Napi::TypeError::New(env, "Expected Buffer or Uint8Array").ThrowAsJavaScriptException();
		return env.Null();
	}

	std::vector<uint8_t> payload;
	std::string err_msg;
	if (!extract_uint8_bytes(info[0], payload, err_msg))
	{
		Napi::TypeError::New(env, err_msg).ThrowAsJavaScriptException();
		return env.Null();
	}
	if (payload.empty())
	{
		Napi::RangeError::New(env, "HID write data must not be empty").ThrowAsJavaScriptException();
		return env.Null();
	}

	if (!state_)
	{
		Napi::Error::New(env, "HID device is closed").ThrowAsJavaScriptException();
		return env.Null();
	}
	std::lock_guard<std::mutex> lock(state_->mu);
	if (state_->handle == nullptr)
	{
		Napi::Error::New(env, "HID device is closed").ThrowAsJavaScriptException();
		return env.Null();
	}

	int ret = hid_write(state_->handle, payload.data(), payload.size());
	if (ret < 0)
	{
		Napi::Error::New(env, format_hid_error(state_->handle, "HID write failed")).ThrowAsJavaScriptException();
		return env.Null();
	}

	return Napi::Number::New(env, ret);
}

Napi::Value NativeHidDevice::WriteAsync(const Napi::CallbackInfo &info)
{
	Napi::Env env = info.Env();
	if (info.Length() < 1)
	{
		return reject_error(env, Napi::TypeError::New(env, "Expected Buffer or Uint8Array"));
	}

	std::vector<uint8_t> payload;
	std::string err_msg;
	if (!extract_uint8_bytes(info[0], payload, err_msg))
	{
		return reject_error(env, Napi::TypeError::New(env, err_msg));
	}
	if (payload.empty())
	{
		return reject_error(env, Napi::RangeError::New(env, "HID write data must not be empty"));
	}

	auto *worker = new GenericWriteWorker(env, state_, std::move(payload));
	Napi::Promise promise = worker->GetPromise();
	worker->Queue();
	return promise;
}

Napi::Value NativeHidDevice::Read(const Napi::CallbackInfo &info)
{
	Napi::Env env = info.Env();
	size_t max_len = kDefaultReadLen;
	int timeout_ms = kDefaultTimeoutMs;

	if (info.Length() >= 1 && !info[0].IsUndefined() && !info[0].IsNull())
	{
		if (!info[0].IsNumber())
		{
			Napi::TypeError::New(env, "maxLength must be a number").ThrowAsJavaScriptException();
			return env.Null();
		}
		max_len = clamp_length(info[0].As<Napi::Number>().Int64Value());
	}

	if (info.Length() >= 2 && !info[1].IsUndefined() && !info[1].IsNull())
	{
		if (!info[1].IsNumber())
		{
			Napi::TypeError::New(env, "timeoutMs must be a number").ThrowAsJavaScriptException();
			return env.Null();
		}
		timeout_ms = info[1].As<Napi::Number>().Int32Value();
	}

	if (!state_)
	{
		Napi::Error::New(env, "HID device is closed").ThrowAsJavaScriptException();
		return env.Null();
	}
	std::lock_guard<std::mutex> lock(state_->mu);
	if (state_->handle == nullptr)
	{
		Napi::Error::New(env, "HID device is closed").ThrowAsJavaScriptException();
		return env.Null();
	}

	std::vector<uint8_t> buf(max_len, 0);
	int ret = hid_read_timeout(state_->handle, buf.data(), buf.size(), timeout_ms);
	if (ret < 0)
	{
		Napi::Error::New(env, format_hid_error(state_->handle, "HID read failed")).ThrowAsJavaScriptException();
		return env.Null();
	}
	if (ret == 0)
	{
		return Napi::Buffer<uint8_t>::New(env, 0);
	}
	return Napi::Buffer<uint8_t>::Copy(env, buf.data(), static_cast<size_t>(ret));
}

Napi::Value NativeHidDevice::ReadAsync(const Napi::CallbackInfo &info)
{
	Napi::Env env = info.Env();
	size_t max_len = kDefaultReadLen;
	int timeout_ms = kDefaultTimeoutMs;

	if (info.Length() >= 1 && !info[0].IsUndefined() && !info[0].IsNull())
	{
		if (!info[0].IsNumber())
		{
			return reject_error(env, Napi::TypeError::New(env, "maxLength must be a number"));
		}
		max_len = clamp_length(info[0].As<Napi::Number>().Int64Value());
	}

	if (info.Length() >= 2 && !info[1].IsUndefined() && !info[1].IsNull())
	{
		if (!info[1].IsNumber())
		{
			return reject_error(env, Napi::TypeError::New(env, "timeoutMs must be a number"));
		}
		timeout_ms = info[1].As<Napi::Number>().Int32Value();
	}

	auto *worker = new GenericReadWorker(env, state_, max_len, timeout_ms);
	Napi::Promise promise = worker->GetPromise();
	worker->Queue();
	return promise;
}

Napi::Value NativeHidDevice::SendFeatureReport(const Napi::CallbackInfo &info)
{
	Napi::Env env = info.Env();
	if (info.Length() < 1)
	{
		Napi::TypeError::New(env, "Expected Buffer or Uint8Array").ThrowAsJavaScriptException();
		return env.Null();
	}

	std::vector<uint8_t> payload;
	std::string err_msg;
	if (!extract_uint8_bytes(info[0], payload, err_msg))
	{
		Napi::TypeError::New(env, err_msg).ThrowAsJavaScriptException();
		return env.Null();
	}
	if (payload.empty())
	{
		Napi::RangeError::New(env, "Feature report data must not be empty").ThrowAsJavaScriptException();
		return env.Null();
	}

	if (!state_)
	{
		Napi::Error::New(env, "HID device is closed").ThrowAsJavaScriptException();
		return env.Null();
	}
	std::lock_guard<std::mutex> lock(state_->mu);
	if (state_->handle == nullptr)
	{
		Napi::Error::New(env, "HID device is closed").ThrowAsJavaScriptException();
		return env.Null();
	}

	int ret = hid_send_feature_report(state_->handle, payload.data(), payload.size());
	if (ret < 0)
	{
		Napi::Error::New(env, format_hid_error(state_->handle, "HID sendFeatureReport failed"))
			.ThrowAsJavaScriptException();
		return env.Null();
	}

	return Napi::Number::New(env, ret);
}

Napi::Value NativeHidDevice::GetFeatureReport(const Napi::CallbackInfo &info)
{
	Napi::Env env = info.Env();
	if (info.Length() < 1 || !info[0].IsNumber())
	{
		Napi::TypeError::New(env, "reportId must be a number").ThrowAsJavaScriptException();
		return env.Null();
	}

	uint8_t report_id = static_cast<uint8_t>(info[0].As<Napi::Number>().Int32Value() & 0xFF);
	size_t length = kDefaultReadLen;

	if (info.Length() >= 2 && !info[1].IsUndefined() && !info[1].IsNull())
	{
		if (!info[1].IsNumber())
		{
			Napi::TypeError::New(env, "length must be a number").ThrowAsJavaScriptException();
			return env.Null();
		}
		length = clamp_length(info[1].As<Napi::Number>().Int64Value());
	}

	if (!state_)
	{
		Napi::Error::New(env, "HID device is closed").ThrowAsJavaScriptException();
		return env.Null();
	}
	std::lock_guard<std::mutex> lock(state_->mu);
	if (state_->handle == nullptr)
	{
		Napi::Error::New(env, "HID device is closed").ThrowAsJavaScriptException();
		return env.Null();
	}

	std::vector<uint8_t> buf(length, 0);
	buf[0] = report_id;
	int ret = hid_get_feature_report(state_->handle, buf.data(), buf.size());
	if (ret < 0)
	{
		Napi::Error::New(env, format_hid_error(state_->handle, "HID getFeatureReport failed"))
			.ThrowAsJavaScriptException();
		return env.Null();
	}
	if (ret == 0)
	{
		return Napi::Buffer<uint8_t>::New(env, 0);
	}
	return Napi::Buffer<uint8_t>::Copy(env, buf.data(), static_cast<size_t>(ret));
}

Napi::Value NativeHidDevice::SetNonBlocking(const Napi::CallbackInfo &info)
{
	Napi::Env env = info.Env();
	if (info.Length() < 1 || !info[0].IsBoolean())
	{
		Napi::TypeError::New(env, "nonblock must be a boolean").ThrowAsJavaScriptException();
		return env.Undefined();
	}

	bool nonblock = info[0].As<Napi::Boolean>().Value();
	if (!state_)
	{
		Napi::Error::New(env, "HID device is closed").ThrowAsJavaScriptException();
		return env.Undefined();
	}
	std::lock_guard<std::mutex> lock(state_->mu);
	if (state_->handle == nullptr)
	{
		Napi::Error::New(env, "HID device is closed").ThrowAsJavaScriptException();
		return env.Undefined();
	}

	int ret = hid_set_nonblocking(state_->handle, nonblock ? 1 : 0);
	if (ret < 0)
	{
		Napi::Error::New(env, format_hid_error(state_->handle, "HID setNonBlocking failed"))
			.ThrowAsJavaScriptException();
	}
	return env.Undefined();
}

Napi::Value NativeHidDevice::GetDeviceInfo(const Napi::CallbackInfo &info)
{
	Napi::Env env = info.Env();
	if (!state_)
	{
		Napi::Error::New(env, "HID device is closed").ThrowAsJavaScriptException();
		return env.Null();
	}
	std::lock_guard<std::mutex> lock(state_->mu);
	if (state_->handle == nullptr)
	{
		Napi::Error::New(env, "HID device is closed").ThrowAsJavaScriptException();
		return env.Null();
	}

	wchar_t manufact[kInfoStringWchars] = {0};
	wchar_t product[kInfoStringWchars] = {0};
	wchar_t serial[kInfoStringWchars] = {0};

	std::string manufact_str;
	std::string product_str;
	std::string serial_str;

	if (hid_get_manufacturer_string(state_->handle, manufact, kInfoStringWchars) == 0)
	{
		manufact[kInfoStringWchars - 1] = L'\0';
		manufact_str = wchar_to_utf8(manufact, kInfoStringWchars);
	}
	if (hid_get_product_string(state_->handle, product, kInfoStringWchars) == 0)
	{
		product[kInfoStringWchars - 1] = L'\0';
		product_str = wchar_to_utf8(product, kInfoStringWchars);
	}
	if (hid_get_serial_number_string(state_->handle, serial, kInfoStringWchars) == 0)
	{
		serial[kInfoStringWchars - 1] = L'\0';
		serial_str = wchar_to_utf8(serial, kInfoStringWchars);
	}

	Napi::Object result = Napi::Object::New(env);
	result.Set("manufacturer", Napi::String::New(env, manufact_str));
	result.Set("product", Napi::String::New(env, product_str));
	result.Set("serialNumber", Napi::String::New(env, serial_str));
	return result;
}

Napi::Value NativeHidDevice::GetReportDescriptor(const Napi::CallbackInfo &info)
{
	Napi::Env env = info.Env();
	if (!state_)
	{
		Napi::Error::New(env, "HID device is closed").ThrowAsJavaScriptException();
		return env.Null();
	}
	std::lock_guard<std::mutex> lock(state_->mu);
	if (state_->handle == nullptr)
	{
		Napi::Error::New(env, "HID device is closed").ThrowAsJavaScriptException();
		return env.Null();
	}

	unsigned char buf[HID_API_MAX_REPORT_DESCRIPTOR_SIZE] = {0};
	int res = hid_get_report_descriptor(state_->handle, buf, sizeof(buf));
	if (res < 0)
	{
		Napi::Error::New(env, format_hid_error(state_->handle, "HID getReportDescriptor failed"))
			.ThrowAsJavaScriptException();
		return env.Null();
	}
	if (res == 0)
	{
		return Napi::Buffer<uint8_t>::New(env, 0);
	}
	return Napi::Buffer<uint8_t>::Copy(env, buf, static_cast<size_t>(res));
}

} // namespace hidhandle_generic
