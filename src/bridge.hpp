#pragma once
#include "records.hpp"
// 仅由已验证来源的本机页面调用。密码随登录消息一次传递，不回显。
static void handleMessage(const string &s) {
    if (s.rfind("records ", 0) == 0)
        recordAction(s);
    else if (s == "hello") {
        ready = true;
        share();
        sendText("ready " + uri);
        sendText("state " + phase + " " + peer);
        if (fixture)
            sendText("fixture");
        if (testing)
            sendText("test " +
                     string(role == "Hxp" ? "sip:Zjy@127.0.0.1:25174" : "sip:Hxp@127.0.0.1:25172"));
    } else if (s == "camera")
        startCamera();
    else if (s == "off")
        stopCamera();
    else if (s == "loaded" && smoke)
        (resize(), SetTimer(win, 2, 1200, nullptr));
    else if (s == "copy") {
        if (OpenClipboard(win)) {
            auto w = wide(uri);
            auto n = (w.size() + 1) * 2;
            auto mem = GlobalAlloc(GMEM_MOVEABLE, n);
            if (mem) {
                auto ptr = GlobalLock(mem);
                if (ptr) {
                    memcpy(ptr, w.c_str(), n);
                    GlobalUnlock(mem);
                    EmptyClipboard();
                    if (SetClipboardData(CF_UNICODETEXT, mem))
                        sendText("copied");
                    else
                        GlobalFree(mem);
                }
            }
            CloseClipboard();
        }
    } else
        command(s);
}
// 在 UI 线程轮询 PJSIP，最多取 8 次，防止持续网络流量饿死窗口消息。
// 共享内存前一帧为预览，后一帧为远端。通知网页前释放互斥锁。
static void processEvents() {
    for (int i = 0; i < 8 && pjsua_handle_events(0) > 0; i++) {
    }
    pumpCamera();
    vector<string> q;
    {
        lock_guard g(logLock);
        q.swap(events);
    }
    for (auto &s : q)
        sendText(s);
    static ULONGLONG last = 0;
    static int shown = 0;
    if (ready && phase == "live") {
        if (GetTickCount64() - last >= 1000) {
            sendText(stats());
            last = GetTickCount64();
        }
        if (shared && shown != frames) {
            {
                lock_guard g(frameLock);
                memcpy(shared + N * 4, remote.data(), N * 4);
                shown = frames;
            }
            sendText("video");
        }
    } else
        shown = frames;
}
