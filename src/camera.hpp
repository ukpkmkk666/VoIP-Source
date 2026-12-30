#pragma once

#include <thread>
static HANDLE captureProcess = nullptr;
static HANDLE mfProcess = nullptr;
static bool useMF = false;
static thread reader;
static atomic<bool> newPreview{}, pipeEnded{};
static bool fixture = false;
static ULONGLONG cameraStarted = 0;

// 用 DirectShow 系统设备枚举器取首个相机名称；不拼接来自网页的命令行。
static wstring firstCamera() {
    ICreateDevEnum *list = nullptr;
    IEnumMoniker *iter = nullptr;
    wstring name;
    if (FAILED(CoCreateInstance(CLSID_SystemDeviceEnum, nullptr, CLSCTX_INPROC_SERVER,
                                IID_ICreateDevEnum, (void **)&list)))
        return name;
    if (list->CreateClassEnumerator(CLSID_VideoInputDeviceCategory, &iter, 0) == S_OK) {
        IMoniker *dev = nullptr;
        while (name.empty() && iter->Next(1, &dev, nullptr) == S_OK) {
            IPropertyBag *bag = nullptr;
            if (SUCCEEDED(dev->BindToStorage(nullptr, nullptr, IID_IPropertyBag, (void **)&bag))) {
                VARIANT v;
                VariantInit(&v);
                if (SUCCEEDED(bag->Read(L"FriendlyName", &v, nullptr)) && v.vt == VT_BSTR)
                    name = v.bstrVal;
                VariantClear(&v);
                bag->Release();
            }
            dev->Release();
        }
        iter->Release();
    }
    list->Release();
    return name;
}
// 独立线程读满一帧才发布，避免 ReadFile 阻塞 UI 或读取半帧。
static void readFrames(HANDLE pipe) {
    Pixels rgba{};
    DWORD used = 0, n = 0;
    while (ReadFile(pipe, rgba.data() + used, DWORD(rgba.size() - used), &n, nullptr) && n) {
        used += n;
        if (used == rgba.size()) {
            lock_guard g(frameLock);
            camera = rgba;
            usePreview = true;
            newPreview = true;
            used = 0;
        }
    }
    CloseHandle(pipe);
    pipeEnded = true;
}
// 子进程仅负责实时帧。窗口关闭或超时时也要释放设备，防止黑屏后无法重开。
static void endProcess(HANDLE &p) {
    if (!p)
        return;
    if (WaitForSingleObject(p, 0) == WAIT_TIMEOUT) {
        TerminateProcess(p, 0);
        WaitForSingleObject(p, 500);
    }
    CloseHandle(p);
    p = nullptr;
}
static void stopCamera() {
    endProcess(mfProcess);
    if (captureProcess) {
        endProcess(captureProcess);
        reader.join();
    }
    {
        lock_guard g(frameLock);
        camera.fill(0);
        usePreview = false;
        newPreview = false;
    }
    sendText("camera off");
}
// 调用方持有读取端，只有本次生产者继承写入端。关闭父进程的写入端后，退出才会触发 EOF。
static HANDLE launchVideo(const wchar_t *file, wstring args, HANDLE input, HANDLE &proc) {
    SECURITY_ATTRIBUTES sa{sizeof(sa), nullptr, TRUE};
    HANDLE rx = nullptr, tx = nullptr;
    if (!CreatePipe(&rx, &tx, &sa, 0))
        return nullptr;
    HANDLE nullFile =
        CreateFileW(L"NUL", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa,
                    OPEN_EXISTING, 0, nullptr);
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdInput = input ? input : nullFile;
    si.hStdOutput = tx;
    si.hStdError = nullFile;
    PROCESS_INFORMATION pi{};
    wstring command = wstring(file) + L" " + args;
    bool ok = nullFile != INVALID_HANDLE_VALUE &&
              SetHandleInformation(rx, HANDLE_FLAG_INHERIT, 0) &&
              (!input || SetHandleInformation(input, HANDLE_FLAG_INHERIT, HANDLE_FLAG_INHERIT)) &&
              CreateProcessW((root / file).c_str(), command.data(), nullptr, nullptr, TRUE,
                             CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi);
    if (nullFile != INVALID_HANDLE_VALUE)
        CloseHandle(nullFile);
    CloseHandle(tx);
    if (!ok) {
        CloseHandle(rx);
        return nullptr;
    }
    CloseHandle(pi.hThread);
    proc = pi.hProcess;
    return rx;
}
static void startCamera() {
    if (captureProcess || (testing && !fixture))
        return;
    auto name = (fixture || useMF) ? L"test" : firstCamera();
    if (name.empty() || name.find(L'"') != wstring::npos) {
        sendText("error 未找到可用的 DirectShow 摄像头");
        return;
    }
    wstring input = fixture ? L"-re -f lavfi -i testsrc2=size=640x480:rate=15"
                            : L"-f dshow -i \"video=" + name + L"\"";
    HANDLE raw = nullptr;
    if (useMF) {
        // 兼容模式绕开 FFmpeg 的 DirectShow 输入，仍使用同一套缩放、补边和像素转换。
        raw =
            launchVideo(L"CameraMF.exe", fixture ? L"--pattern" : L"--camera", nullptr, mfProcess);
        if (!raw) {
            sendText("error 无法启动 CameraMF.exe，请完整解压兼容版");
            return;
        }
        input = L"-f image2pipe -framerate 15 -probesize 32 -analyzeduration 1 -c:v bmp -i pipe:0";
    }
    // FFmpeg 负责解码设备输出、缩放和 RGBA 转换；OpenH264 负责 RTP 视频编码。
    wstring cmd = L"-nostdin -loglevel error " + input + L" -an -vf " +
                  (useMF ? L"format=rgb24," : L"") +
                  L"fps=15,scale=320:240:force_original_aspect_ratio=decrease,pad=320:240:(ow-iw)/"
                  L"2:(oh-ih)/2 -pix_fmt rgba -f rawvideo pipe:1";
    HANDLE rx = launchVideo(L"ffmpeg.exe", cmd, raw, captureProcess);
    if (raw)
        CloseHandle(raw);
    if (!rx) {
        endProcess(mfProcess);
        sendText("error 无法启动 ffmpeg.exe");
        return;
    }
    pipeEnded = false;
    cameraStarted = GetTickCount64();
    reader = thread(readFrames, rx);
}
static void pumpCamera() {
    if (!captureProcess)
        return;
    if (pipeEnded || (cameraStarted && !newPreview &&
                      GetTickCount64() - cameraStarted > (useMF ? 16000 : 9000))) {
        DWORD code = 0;
        bool mfError =
            mfProcess && GetExitCodeProcess(mfProcess, &code) && code != STILL_ACTIVE && code;
        if (!mfError)
            GetExitCodeProcess(captureProcess, &code);
        char hex[16]{};
        snprintf(hex, sizeof(hex), "0x%08lX", code);
        string message = mfError ? "Media Foundation" : "FFmpeg";
        message += code == STILL_ACTIVE ? " 等待首帧超时" : " 采集结束 " + string(hex);
        stopCamera();
        sendText("error " + message +
                 (useMF ? "，请检查相机权限及设备占用" : "，可尝试兼容启动脚本"));
        return;
    }
    if (newPreview && shared) {
        {
            lock_guard g(frameLock);
            memcpy(shared, camera.data(), N * 4);
            newPreview = false;
        }
        cameraStarted = 0;
        sendText("preview");
    }
}
