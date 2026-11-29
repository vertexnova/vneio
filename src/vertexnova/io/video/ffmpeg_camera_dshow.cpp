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
 * @brief Windows camera through FFmpeg's dshow input, with DirectShow device enumeration.
 *
 * CMake defines WIN32_LEAN_AND_MEAN and NOMINMAX for this file.
 */

#include "ffmpeg_camera.h"

#include <windows.h>
#include <dshow.h>

#include <string>
#include <vector>

extern "C" {
#include <libavdevice/avdevice.h>
}

namespace vne::io::video::detail {

namespace {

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

/** Enumerates DirectShow video capture devices as FFmpeg dshow URLs ("video=<FriendlyName>"). */
[[nodiscard]] std::vector<std::string> enumerateDshowVideoDeviceUrls() {
    std::vector<std::string> urls;

    const HRESULT init_hr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    const bool should_uninit = (init_hr == S_OK);
    if (FAILED(init_hr) && init_hr != RPC_E_CHANGED_MODE) {
        return urls;
    }

    ICreateDevEnum* dev_enum = nullptr;
    HRESULT hr = CoCreateInstance(CLSID_SystemDeviceEnum,
                                  nullptr,
                                  CLSCTX_INPROC_SERVER,
                                  IID_ICreateDevEnum,
                                  reinterpret_cast<void**>(&dev_enum));
    if (FAILED(hr) || dev_enum == nullptr) {
        if (should_uninit) {
            CoUninitialize();
        }
        return urls;
    }

    IEnumMoniker* enum_moniker = nullptr;
    hr = dev_enum->CreateClassEnumerator(CLSID_VideoInputDeviceCategory, &enum_moniker, 0);
    if (hr != S_OK || enum_moniker == nullptr) {
        dev_enum->Release();
        if (should_uninit) {
            CoUninitialize();
        }
        return urls;
    }

    IMoniker* moniker = nullptr;
    while (enum_moniker->Next(1, &moniker, nullptr) == S_OK && moniker != nullptr) {
        IPropertyBag* props = nullptr;
        hr = moniker->BindToStorage(nullptr, nullptr, IID_IPropertyBag, reinterpret_cast<void**>(&props));
        if (SUCCEEDED(hr) && props != nullptr) {
            VARIANT name;
            VariantInit(&name);
            if (SUCCEEDED(props->Read(L"FriendlyName", &name, nullptr)) && name.vt == VT_BSTR
                && name.bstrVal != nullptr) {
                const std::string friendly = wideToUtf8(name.bstrVal);
                if (!friendly.empty()) {
                    urls.push_back("video=" + friendly);
                }
            }
            VariantClear(&name);
            props->Release();
        }
        moniker->Release();
        moniker = nullptr;
    }

    enum_moniker->Release();
    dev_enum->Release();
    if (should_uninit) {
        CoUninitialize();
    }
    return urls;
}

}  // namespace

void registerCameraDevices() {
    avdevice_register_all();
}

CameraSpec defaultCameraSpec() {
    // Prefer the live DirectShow names; fall back to common labels if enumeration finds nothing.
    CameraSpec spec{"dshow", enumerateDshowVideoDeviceUrls()};
    for (const char* fallback : {"video=Integrated Camera", "video=USB Camera"}) {
        bool has_url = false;
        for (const std::string& url : spec.urls) {
            has_url = has_url || url == fallback;
        }
        if (!has_url) {
            spec.urls.emplace_back(fallback);
        }
    }
    return spec;
}

}  // namespace vne::io::video::detail
