#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <mferror.h>
#include <wrl/client.h>
#include <vector>
#include <cstring>
using Microsoft::WRL::ComPtr;

// 独立进程只读视频设备。摄像头驱动与 FFmpeg 分开运行，失败时把 HRESULT 交给主窗口。
static void check(HRESULT hr) {
    if (FAILED(hr))
        throw hr;
}
static void writeBytes(const void *data, DWORD bytes) {
    DWORD written = 0;
    if (!WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), data, bytes, &written, nullptr) ||
        written != bytes)
        throw HRESULT_FROM_WIN32(ERROR_BROKEN_PIPE);
}
// 管道中的每帧自带尺寸，内存格式为从上到下的 BGRX，不在磁盘保存 BMP。
static void sendFrame(const BYTE *top, LONG pitch, UINT32 width, UINT32 height) {
    const DWORD row = width * 4;
    BITMAPINFOHEADER info{};
    info.biSize = sizeof(info);
    info.biWidth = width;
    info.biHeight = -LONG(height);
    info.biPlanes = 1;
    info.biBitCount = 32;
    info.biSizeImage = row * height;
    BITMAPFILEHEADER header{};
    header.bfType = 0x4D42;
    header.bfOffBits = sizeof(header) + sizeof(info);
    header.bfSize = header.bfOffBits + info.biSizeImage;
    writeBytes(&header, sizeof(header));
    writeBytes(&info, sizeof(info));
    if (pitch == LONG(row))
        writeBytes(top, info.biSizeImage);
    else
        for (UINT32 y = 0; y < height; ++y)
            writeBytes(top + ptrdiff_t(y) * pitch, row);
}
static void sendSample(IMFSample *sample, IMFMediaType *type) {
    UINT32 w, h;
    check(MFGetAttributeSize(type, MF_MT_FRAME_SIZE, &w, &h));
    if (!w || !h || w > 8192 || h > 8192)
        throw MF_E_INVALIDMEDIATYPE;
    GUID subtype;
    check(type->GetGUID(MF_MT_SUBTYPE, &subtype));
    if (subtype != MFVideoFormat_RGB32)
        throw MF_E_INVALIDMEDIATYPE;
    ComPtr<IMFMediaBuffer> buffer;
    check(sample->ConvertToContiguousBuffer(&buffer));
    ComPtr<IMF2DBuffer> surface;
    BYTE *pixels = nullptr;
    LONG pitch = 0;
    // Lock2D 给出第一条可见扫描线与带符号的行距，兼容倒置的 RGB 图像。
    if (SUCCEEDED(buffer.As(&surface)) && SUCCEEDED(surface->Lock2D(&pixels, &pitch))) {
        try {
            sendFrame(pixels, pitch, w, h);
        } catch (...) {
            surface->Unlock2D();
            throw;
        }
        check(surface->Unlock2D());
        return;
    }
    DWORD used = 0;
    check(buffer->Lock(&pixels, nullptr, &used));
    try {
        UINT32 stride;
        pitch =
            SUCCEEDED(type->GetUINT32(MF_MT_DEFAULT_STRIDE, &stride)) ? LONG(stride) : -LONG(w * 4);
        auto step = static_cast<ULONGLONG>(std::abs(static_cast<long long>(pitch)));
        if (step < w * 4 || step * (h - 1) + w * 4 > used)
            throw MF_E_BUFFERTOOSMALL;
        if (pitch < 0)
            pixels += step * (h - 1);
        sendFrame(pixels, pitch, w, h);
    } catch (...) {
        buffer->Unlock();
        throw;
    }
    check(buffer->Unlock());
}
static void stream(IMFMediaSource *source) {
    ComPtr<IMFAttributes> settings;
    check(MFCreateAttributes(&settings, 1));
    check(settings->SetUINT32(MF_SOURCE_READER_ENABLE_VIDEO_PROCESSING, TRUE));
    ComPtr<IMFSourceReader> reader;
    check(MFCreateSourceReaderFromMediaSource(source, settings.Get(), &reader));
    constexpr DWORD video = MF_SOURCE_READER_FIRST_VIDEO_STREAM;
    // 优先选常见的 640x480 以减少 USB 与管道带宽。没有该尺寸就沿用设备默认格式。
    for (DWORD i = 0; i < 256; ++i) {
        ComPtr<IMFMediaType> native;
        if (FAILED(reader->GetNativeMediaType(video, i, &native)))
            break;
        UINT32 w, h, num, den;
        if (SUCCEEDED(MFGetAttributeSize(native.Get(), MF_MT_FRAME_SIZE, &w, &h)) && w == 640 &&
            h == 480 &&
            SUCCEEDED(MFGetAttributeRatio(native.Get(), MF_MT_FRAME_RATE, &num, &den)) && den &&
            num >= 15 * den && num <= 30 * den &&
            SUCCEEDED(reader->SetCurrentMediaType(video, nullptr, native.Get())))
            break;
    }
    ComPtr<IMFMediaType> rgb;
    check(MFCreateMediaType(&rgb));
    check(rgb->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video));
    check(rgb->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_RGB32));
    check(reader->SetCurrentMediaType(video, nullptr, rgb.Get()));
    ComPtr<IMFMediaType> type;
    check(reader->GetCurrentMediaType(video, &type));
    LONGLONG due = 0;
    for (;;) {
        DWORD flags = 0;
        LONGLONG timestamp = 0;
        ComPtr<IMFSample> sample;
        check(reader->ReadSample(video, 0, nullptr, &flags, &timestamp, &sample));
        if (flags & (MF_SOURCE_READERF_ENDOFSTREAM | MF_SOURCE_READERF_ERROR))
            throw E_FAIL;
        if (flags & MF_SOURCE_READERF_CURRENTMEDIATYPECHANGED)
            check(reader->GetCurrentMediaType(video, type.ReleaseAndGetAddressOf()));
        if (!sample)
            continue;
        // MF 时间戳单位为 100 ns，按约 15 帧/秒送入 FFmpeg。
        if (due && timestamp < due - 10000 && timestamp > due - 10000000)
            continue;
        sendSample(sample.Get(), type.Get());
        due = timestamp + 10000000 / 15;
    }
}
static void camera() {
    ComPtr<IMFAttributes> filter;
    check(MFCreateAttributes(&filter, 1));
    check(filter->SetGUID(MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE,
                          MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE_VIDCAP_GUID));
    IMFActivate **devices = nullptr;
    UINT32 count = 0;
    check(MFEnumDeviceSources(filter.Get(), &devices, &count));
    ComPtr<IMFMediaSource> source;
    HRESULT hr = count ? devices[0]->ActivateObject(IID_PPV_ARGS(&source))
                       : HRESULT_FROM_WIN32(ERROR_NOT_FOUND);
    for (UINT32 i = 0; i < count; ++i)
        devices[i]->Release();
    CoTaskMemFree(devices);
    check(hr);
    try {
        stream(source.Get());
    } catch (...) {
        source->Shutdown();
        throw;
    }
}
// 自动测试仅用内存色块，绝不枚举或开启物理设备。
static void pattern() {
    ComPtr<IMFMediaType> type;
    check(MFCreateMediaType(&type));
    check(type->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video));
    check(type->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_RGB32));
    check(MFSetAttributeSize(type.Get(), MF_MT_FRAME_SIZE, 640, 480));
    check(type->SetUINT32(MF_MT_DEFAULT_STRIDE, 640 * 4));
    ComPtr<IMFSample> sample;
    ComPtr<IMFMediaBuffer> buf;
    check(MFCreateSample(&sample));
    check(MFCreateMemoryBuffer(640 * 480 * 4, &buf));
    check(sample->AddBuffer(buf.Get()));
    for (unsigned t = 0;; ++t) {
        BYTE *data = nullptr;
        check(buf->Lock(&data, nullptr, nullptr));
        auto pixels = reinterpret_cast<DWORD *>(data);
        for (unsigned i = 0; i < 640 * 480; ++i)
            pixels[i] = ((i % 640 + t * 4) % 255) << 16 | ((i / 640) % 255) << 8 | 64;
        check(buf->Unlock());
        check(buf->SetCurrentLength(640 * 480 * 4));
        sendSample(sample.Get(), type.Get());
        Sleep(66);
    }
}
int main(int argc, char **argv) {
    if (argc != 2 || GetFileType(GetStdHandle(STD_OUTPUT_HANDLE)) != FILE_TYPE_PIPE)
        return 2;
    HRESULT result = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    if (FAILED(result))
        return result;
    result = MFStartup(MF_VERSION);
    if (SUCCEEDED(result)) {
        try {
            if (!strcmp(argv[1], "--pattern"))
                pattern();
            else if (!strcmp(argv[1], "--camera"))
                camera();
            else
                result = E_INVALIDARG;
        } catch (HRESULT hr) {
            result = hr;
        } catch (...) {
            result = E_FAIL;
        }
        MFShutdown();
    }
    CoUninitialize();
    return result;
}
