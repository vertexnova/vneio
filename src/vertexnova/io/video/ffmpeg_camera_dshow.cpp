/* ---------------------------------------------------------------------
 * Copyright (c) 2026 Ajeet Singh Yadav. All rights reserved.
 * Licensed under the Apache License, Version 2.0 (the "License")
 *
 * Author:    Ajeet Singh Yadav
 * Created:   July 2026
 *
 * Autodoc:   yes
 * ---------------------------------------------------------------------- */

/**
 * @file ffmpeg_camera_dshow.cpp
 * @brief Windows cameras through FFmpeg's dshow input, with DirectShow device enumeration.
 *
 * A camera's id is its DirectShow moniker display name with ':' replaced by '_', the "alternative name" FFmpeg's
 * dshow input accepts. It is unique per device and does not change when another camera with the same friendly
 * name is plugged in, so an application can store it. The friendly name ("Integrated Camera") is the display name,
 * and the id only when a device has no moniker name and its friendly name holds no ':' (dshow's separator).
 *
 * CMake defines WIN32_LEAN_AND_MEAN and NOMINMAX for this file.
 */

#include "ffmpeg_camera.h"

#include <windows.h>
#include <dshow.h>
#include <objbase.h>
#include <oleauto.h>

#include <algorithm>
#include <string>
#include <utility>
#include <vector>

extern "C" {
#include <libavdevice/avdevice.h>
}

namespace {

using vne::io::video::CameraInfo;

[[nodiscard]] std::string wideToUtf8(const wchar_t* wide) {
    if (wide == nullptr || wide[0] == L'\0') {
        return {};
    }
    const int bytes = WideCharToMultiByte(CP_UTF8, 0, wide, -1, nullptr, 0, nullptr, nullptr);
    if (bytes <= 1) {
        return {};
    }
    std::string utf8(static_cast<std::size_t>(bytes - 1), '\0');
    WideCharToMultiByte(CP_UTF8, 0, wide, -1, utf8.data(), bytes, nullptr, nullptr);
    return utf8;
}

/** One DirectShow video input: its friendly name and its moniker display name in dshow's ':'-free spelling. */
struct DshowDevice {
    std::string friendly_name;
    std::string unique_name;
};

/** The moniker's display name with ':' replaced by '_', as FFmpeg's dshow input spells alternative names. */
[[nodiscard]] std::string uniqueName(IMoniker* moniker) {
    IBindCtx* bind_ctx = nullptr;
    if (FAILED(CreateBindCtx(0, &bind_ctx)) || bind_ctx == nullptr) {
        return {};
    }
    LPOLESTR display_name = nullptr;
    std::string name;
    if (SUCCEEDED(moniker->GetDisplayName(bind_ctx, nullptr, &display_name)) && display_name != nullptr) {
        name = wideToUtf8(display_name);
        CoTaskMemFree(display_name);
    }
    bind_ctx->Release();
    std::replace(name.begin(), name.end(), ':', '_');
    return name;
}

[[nodiscard]] std::string friendlyName(IMoniker* moniker) {
    IPropertyBag* props = nullptr;
    if (FAILED(moniker->BindToStorage(nullptr, nullptr, IID_IPropertyBag, reinterpret_cast<void**>(&props)))
        || props == nullptr) {
        return {};
    }
    std::string friendly;
    VARIANT value;
    VariantInit(&value);
    if (SUCCEEDED(props->Read(L"FriendlyName", &value, nullptr)) && value.vt == VT_BSTR && value.bstrVal != nullptr) {
        friendly = wideToUtf8(value.bstrVal);
    }
    VariantClear(&value);
    props->Release();
    return friendly;
}

/** Enumerates the DirectShow video input devices. COM is initialised for the call when the thread has none. */
[[nodiscard]] std::vector<DshowDevice> enumerateDshowVideoDevices() {
    std::vector<DshowDevice> devices;

    const HRESULT init_hr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    const bool should_uninit = SUCCEEDED(init_hr);  // S_OK or S_FALSE both need a matching CoUninitialize
    if (FAILED(init_hr) && init_hr != RPC_E_CHANGED_MODE) {
        return devices;
    }

    ICreateDevEnum* dev_enum = nullptr;
    HRESULT hr = CoCreateInstance(CLSID_SystemDeviceEnum,
                                  nullptr,
                                  CLSCTX_INPROC_SERVER,
                                  IID_ICreateDevEnum,
                                  reinterpret_cast<void**>(&dev_enum));
    IEnumMoniker* enum_moniker = nullptr;
    if (SUCCEEDED(hr) && dev_enum != nullptr) {
        hr = dev_enum->CreateClassEnumerator(CLSID_VideoInputDeviceCategory, &enum_moniker, 0);
    }
    if (hr == S_OK && enum_moniker != nullptr) {
        IMoniker* moniker = nullptr;
        while (enum_moniker->Next(1, &moniker, nullptr) == S_OK && moniker != nullptr) {
            DshowDevice device{friendlyName(moniker), uniqueName(moniker)};
            if (!device.friendly_name.empty() || !device.unique_name.empty()) {
                devices.push_back(std::move(device));
            }
            moniker->Release();
            moniker = nullptr;
        }
        enum_moniker->Release();
    }
    if (dev_enum != nullptr) {
        dev_enum->Release();
    }
    if (should_uninit) {
        CoUninitialize();
    }
    return devices;
}

}  // namespace

namespace vne::io::video::detail {

void registerCameraDevices() {
    avdevice_register_all();
}

CameraInput cameraInput() {
    CameraInput input;
    input.input_format = "dshow";
    input.modes = {
        {{"video_size", "640x480"}, {"framerate", "30"}, {"vcodec", "mjpeg"}},  // light on USB 2 bandwidth
        {{"video_size", "640x480"}, {"framerate", "30"}},
        {},  // the device's own default mode
    };
    // The real-time buffer default (3 MB) overflows within a second of raw HD frames.
    input.live_options = {{"rtbufsize", "64M"}};
    return input;
}

std::vector<CameraInfo> listCameraDevices() {
    const std::vector<DshowDevice> devices = enumerateDshowVideoDevices();
    std::vector<CameraInfo> cameras;
    cameras.reserve(devices.size());
    for (const DshowDevice& device : devices) {
        std::string id;
        if (!device.unique_name.empty()) {
            id = device.unique_name;
        } else if (!device.friendly_name.empty() && device.friendly_name.find(':') == std::string::npos) {
            id = device.friendly_name;
        } else {
            continue;  // no name dshow could open it by
        }
        const bool is_duplicate =
            std::any_of(cameras.begin(), cameras.end(), [&id](const CameraInfo& listed) { return listed.id == id; });
        if (!is_duplicate) {
            cameras.push_back(
                {std::move(id), device.friendly_name.empty() ? device.unique_name : device.friendly_name});
        }
    }
    return cameras;
}

std::string cameraUrl(const std::string& camera_id) {
    return "video=" + camera_id;
}

}  // namespace vne::io::video::detail
