#define WIN32_LEAN_AND_MEAN 1
#include <winsock2.h>
#include <windows.h>
#include <shlwapi.h>
#include <shellapi.h>
#include <dshow.h>
#include <WebView2.h>
#include <filesystem>
#include <fstream>
#include <functional>
#include <algorithm>
#include "phone.hpp"
namespace fs = std::filesystem;
static HWND win;
static IStream *captureStream;
struct Capture final : ICoreWebView2CapturePreviewCompletedHandler {
    LONG refs = 1;
    ULONG STDMETHODCALLTYPE AddRef() override { return InterlockedIncrement(&refs); }
    ULONG STDMETHODCALLTYPE Release() override {
        auto n = InterlockedDecrement(&refs);
        if (!n)
            delete this;
        return n;
    }
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id, void **p) override {
        IID iid;
        IIDFromString(L"{697e05e9-3d8f-45fa-96f4-8ffe1ededaf5}", &iid);
        if (id != IID_IUnknown && id != iid) {
            *p = nullptr;
            return E_NOINTERFACE;
        }
        *p = static_cast<ICoreWebView2CapturePreviewCompletedHandler *>(this);
        AddRef();
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE Invoke(HRESULT h) override {
        captureStream->Commit(STGC_DEFAULT);
        captureStream->Release();
        captureStream = nullptr;
        PostMessage(win, WM_CLOSE, 0, 0);
        return S_OK;
    }
};
static ICoreWebView2Controller *ctl;
static ICoreWebView2 *view;
static ICoreWebView2Environment *env;
static ICoreWebView2SharedBuffer *buffer;
static BYTE *shared;
static bool ready = false, smoke = false;
static string role = "Hxp", ip;
static fs::path root;
static wstring wide(const string &s) {
    wstring r(s.size(), 0);
    r.resize(MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), r.data(), int(r.size())));
    return r;
}
static string utf8(const wchar_t *s) {
    string r(wcslen(s) * 4, 0);
    r.resize(WideCharToMultiByte(CP_UTF8, 0, s, wcslen(s), r.data(), r.size(), nullptr, nullptr));
    return r;
}
static void sendText(string s) {
    if (ready)
        view->PostWebMessageAsString(wide(s).c_str());
}
static void fail(HRESULT h) {
    if (SUCCEEDED(h))
        return;
    wchar_t msg[90];
    swprintf(msg, 90, L"WebView2 初始化失败  0x%08lX", h);
    if (!smoke)
        MessageBoxW(win, msg, L"VoIP", MB_ICONERROR);
    PostMessage(win, WM_CLOSE, 0, 0);
}
template <class I, class A, class B> struct Handler final : I {
    LONG refs = 1;
    function<HRESULT(A, B)> fn;
    Handler(function<HRESULT(A, B)> f) : fn(f) {}
    ULONG STDMETHODCALLTYPE AddRef() override { return InterlockedIncrement(&refs); }
    ULONG STDMETHODCALLTYPE Release() override {
        auto n = InterlockedDecrement(&refs);
        if (!n)
            delete this;
        return n;
    }
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id, void **out) override {
        if (!out)
            return E_POINTER;
        const wchar_t *name =
            is_same_v<I, ICoreWebView2NavigationStartingEventHandler>
                ? L"{9adbe429-f36d-432b-9ddc-f8881fbd76e3}"
            : is_same_v<I, ICoreWebView2WebMessageReceivedEventHandler>
                ? L"{57213f19-00e6-49fa-8e07-898ea01ecbd2}"
            : is_same_v<I, ICoreWebView2CreateCoreWebView2ControllerCompletedHandler>
                ? L"{6c4819f3-c9b7-4260-8127-c9f5bde7f68c}"
                : L"{4e8a3389-c9d8-4bd2-b6b5-124fee6cc14d}";
        IID iid;
        IIDFromString(name, &iid);
        if (id != IID_IUnknown && id != iid) {
            *out = nullptr;
            return E_NOINTERFACE;
        }
        *out = static_cast<I *>(this);
        AddRef();
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE Invoke(A a, B b) override { return fn(a, b); }
};
template <class T> T *query(IUnknown *o, const wchar_t *str) {
    IID iid;
    IIDFromString(str, &iid);
    T *p = nullptr;
    fail(o->QueryInterface(iid, (void **)&p));
    return p;
}
static void share() {
    auto e = query<ICoreWebView2Environment12>(env, L"{f503db9b-739f-48dd-b151-fdfcf253f54e}");
    auto v = query<ICoreWebView2_17>(view, L"{702e75d4-fd44-434d-9d70-1a68a6b1192a}");
    if (!e || !v)
        return;
    if (!buffer)
        fail(e->CreateSharedBuffer(N * 8, &buffer));
    if (buffer) {
        fail(buffer->get_Buffer(&shared));
        fail(v->PostSharedBufferToScript(buffer, COREWEBVIEW2_SHARED_BUFFER_ACCESS_READ_ONLY,
                                         L"{}"));
    }
    v->Release();
    e->Release();
}
static int GetDeviceCapsForDpi() {
    HDC h = GetDC(win);
    int dpi = GetDeviceCaps(h, LOGPIXELSX);
    ReleaseDC(win, h);
    return dpi;
}
static void resize() {
    RECT r;
    GetClientRect(win, &r);
    if (ctl) {
        ctl->put_Bounds(r);
        double scale = std::clamp(std::min(r.right / 1130., r.bottom / 700.), 0.84, 1.65);
        ctl->put_ZoomFactor(scale * 96.0 / GetDeviceCapsForDpi());
    }
}
static const wchar_t *home = L"https://voip.example/index.html";
#include "camera.hpp"
#include "bridge.hpp"
static HRESULT controller(HRESULT h, ICoreWebView2Controller *c) {
    if (!c) {
        fail(FAILED(h) ? h : E_FAIL);
        return S_OK;
    }
    ctl = c;
    c->AddRef();
    resize();
    c->get_CoreWebView2(&view);
    auto v = query<ICoreWebView2_3>(view, L"{A0D6DF20-3B92-416D-AA0C-437A9C727857}");
    if (!v)
        return S_OK;
    fail(v->SetVirtualHostNameToFolderMapping(L"voip.example", (root / L"web").c_str(),
                                              COREWEBVIEW2_HOST_RESOURCE_ACCESS_KIND_DENY));
    v->Release();
    EventRegistrationToken tok;
    auto nav = new Handler<ICoreWebView2NavigationStartingEventHandler, ICoreWebView2 *,
                           ICoreWebView2NavigationStartingEventArgs *>([](auto, auto a) {
        LPWSTR u = nullptr;
        a->get_Uri(&u);
        a->put_Cancel(!u || wcscmp(home, u) != 0);
        CoTaskMemFree(u);
        return S_OK;
    });
    view->add_NavigationStarting(nav, &tok);
    nav->Release();
    auto msg = new Handler<ICoreWebView2WebMessageReceivedEventHandler, ICoreWebView2 *,
                           ICoreWebView2WebMessageReceivedEventArgs *>([](auto, auto a) {
        LPWSTR u = nullptr;
        a->get_Source(&u);
        bool local = u && !wcscmp(home, u);
        CoTaskMemFree(u);
        LPWSTR raw = nullptr;
        if (!local || FAILED(a->TryGetWebMessageAsString(&raw)))
            return S_OK;
        string s = utf8(raw);
        CoTaskMemFree(raw);
        handleMessage(s);
        return S_OK;
    });
    view->add_WebMessageReceived(msg, &tok);
    msg->Release();
    fail(view->Navigate(home));
    return S_OK;
}
static HRESULT environment(HRESULT h, ICoreWebView2Environment *e) {
    if (!e) {
        fail(FAILED(h) ? h : E_FAIL);
        return S_OK;
    }
    env = e;
    e->AddRef();
    auto cb = new Handler<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler, HRESULT,
                          ICoreWebView2Controller *>(controller);
    fail(e->CreateCoreWebView2Controller(win, cb));
    cb->Release();
    return S_OK;
}
static LRESULT CALLBACK proc(HWND w, UINT m, WPARAM a, LPARAM b) {
    if (m == WM_GETMINMAXINFO) {
        ((MINMAXINFO *)b)->ptMinTrackSize = {960, 650};
        return 0;
    }
    if (m == WM_SIZE) {
        resize();
        return 0;
    }
    if (m == WM_CLOSE) {
        DestroyWindow(w);
        return 0;
    }
    if (m == WM_DESTROY) {
        PostQuitMessage(0);
        return 0;
    }
    if (m == WM_TIMER && a == 2) {
        KillTimer(w, 2);
        IStream *out = nullptr;
        if (SUCCEEDED(SHCreateStreamOnFileEx((root.parent_path() / L"work" / L"screen.png").c_str(),
                                             STGM_CREATE | STGM_WRITE | STGM_SHARE_EXCLUSIVE, 0,
                                             TRUE, nullptr, &out))) {
            captureStream = out;
            auto cb = new Capture;
            fail(view->CapturePreview(COREWEBVIEW2_CAPTURE_PREVIEW_IMAGE_FORMAT_PNG, out, cb));
            cb->Release();
        }
        SetTimer(w, 3, 6000, nullptr);
        return 0;
    }
    if (m == WM_TIMER && a == 3) {
        PostMessage(w, WM_CLOSE, 0, 0);
        return 0;
    }
    if (m == WM_TIMER && a == 1) {
        processEvents();
        return 0;
    }
    return DefWindowProcW(w, m, a, b);
}
int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, LPWSTR, int) {
    SetProcessDPIAware();
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    wchar_t path[4096];
    GetModuleFileNameW(nullptr, path, 4096);
    root = fs::path(path).parent_path();
    int argc;
    auto args = CommandLineToArgvW(GetCommandLineW(), &argc);
    for (int i = 1; i < argc; i++) {
        wstring p = args[i];
        if (p == L"--zjy")
            role = "Zjy";
        if (p == L"--test")
            testing = true;
        if (p == L"--fixture")
            fixture = true;
        if (p == L"--mf")
            useMF = true;
        if (p == L"--smoke")
            smoke = testing = true;
        if (p == L"--bind-ip" && i + 1 < argc)
            ip = utf8(args[++i]);
    }
    LocalFree(args);
    try {
        if (!testing)
            fixture = false;
        if (testing)
            ip = "127.0.0.1";
        if (ip.empty()) {
            pj_init();
            pj_sockaddr addr;
            must(pj_gethostip(pj_AF_INET(), &addr));
            char tmp[100];
            ip = pj_sockaddr_print(&addr, tmp, sizeof tmp, 0);
            pj_shutdown();
        }
        bool a = role == "Hxp";
        startPhone(ip, role, testing ? (a ? 25172 : 25174) : 5080,
                   testing ? (a ? 24200 : 24220) : 4000);
        WNDCLASSW wc{};
        wc.lpfnWndProc = proc;
        wc.hInstance = inst;
        wc.lpszClassName = L"VoIP218";
        wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
        RegisterClassW(&wc);
        win =
            CreateWindowW(wc.lpszClassName,
                          useMF ? L"计算机网络实践大作业 · 相机兼容模式" : L"计算机网络实践大作业",
                          WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT, 1200, 780, nullptr,
                          nullptr, inst, nullptr);
        if (!smoke)
            ShowWindow(win, SW_SHOW);
        else
            SetWindowPos(win, HWND_BOTTOM, -10000, -10000, 1200, 780,
                         SWP_NOACTIVATE | SWP_SHOWWINDOW);
        auto cb = new Handler<ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler, HRESULT,
                              ICoreWebView2Environment *>(environment);
        fail(CreateCoreWebView2EnvironmentWithOptions(
            nullptr,
            ((smoke ? root.parent_path() / L"work" : root) / (L"profile-" + wide(role))).c_str(),
            nullptr, cb));
        cb->Release();
        SetTimer(win, 1, 12, nullptr);
        if (smoke)
            SetTimer(win, 3, fixture ? 35000 : 14000, nullptr);
        MSG msg;
        while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        stopCamera();
        if (ctl)
            ctl->Close();
        if (buffer)
            buffer->Release();
        if (view)
            view->Release();
        if (ctl)
            ctl->Release();
        if (env)
            env->Release();
        stopPhone();
        CoUninitialize();
        return ready ? 0 : 1;
    } catch (exception &e) {
        if (!smoke)
            MessageBoxW(nullptr, wide(e.what()).c_str(), L"初始化失败", MB_ICONERROR);
        return 2;
    }
}

