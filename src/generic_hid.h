#ifndef GENERIC_HID_H
#define GENERIC_HID_H

#include <napi.h>
#include <cstddef>
#include <memory>
#include <mutex>
#include <string>

#include <hidapi.h>

namespace hidhandle_generic
{

struct DeviceHandleState
{
	std::mutex mu;
	hid_device *handle = nullptr;
};

struct AddonData
{
	Napi::FunctionReference nativeHidCtor;
};

std::string wchar_to_utf8(const wchar_t *wstr, size_t max_len);
std::wstring utf8_to_wstring(const std::string &utf8);

void CloseAllNativeDevices();

Napi::Value EnumerateDevicesJs(const Napi::CallbackInfo &info);

class NativeHidDevice : public Napi::ObjectWrap<NativeHidDevice>
{
public:
	static Napi::Function Init(Napi::Env env, Napi::Object exports, AddonData *addon_data);

	explicit NativeHidDevice(const Napi::CallbackInfo &info);
	~NativeHidDevice() override;

private:
	static Napi::Value OpenByPath(const Napi::CallbackInfo &info);
	static Napi::Value Open(const Napi::CallbackInfo &info);

	Napi::Value IsOpen(const Napi::CallbackInfo &info);
	Napi::Value Close(const Napi::CallbackInfo &info);
	Napi::Value Write(const Napi::CallbackInfo &info);
	Napi::Value WriteAsync(const Napi::CallbackInfo &info);
	Napi::Value Read(const Napi::CallbackInfo &info);
	Napi::Value ReadAsync(const Napi::CallbackInfo &info);
	Napi::Value SendFeatureReport(const Napi::CallbackInfo &info);
	Napi::Value GetFeatureReport(const Napi::CallbackInfo &info);
	Napi::Value SetNonBlocking(const Napi::CallbackInfo &info);
	Napi::Value GetDeviceInfo(const Napi::CallbackInfo &info);
	Napi::Value GetReportDescriptor(const Napi::CallbackInfo &info);

	std::shared_ptr<DeviceHandleState> state_;
};

} // namespace hidhandle_generic

#endif
