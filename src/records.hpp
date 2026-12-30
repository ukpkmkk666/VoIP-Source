#pragma once
// 网页只能指定两种文件类型。目录与文件名由宿主固定生成，不接收外部路径。
static fs::path recordsFolder() {
    auto dir = root / L"通信记录";
    fs::create_directories(dir);
    return dir;
}
static void recordAction(const string &s) {
    try {
        if (s == "records open") {
            if ((INT_PTR)ShellExecuteW(win, L"open", recordsFolder().c_str(), nullptr, nullptr,
                                       SW_SHOWNORMAL) <= 32)
                throw runtime_error("open");
            return;
        }
        bool html = s.rfind("records report ", 0) == 0;
        if (!html && s.rfind("records json ", 0) != 0)
            return;
        auto data = s.substr(html ? 15 : 13);
        if (data.empty() || data.size() > 32 * 1024 * 1024)
            throw runtime_error("length");
        if (html)
            data = "<!doctype html><html lang=zh-CN><meta charset=utf-8>"
                   "<meta http-equiv=\"Content-Security-Policy\" content=\"default-src 'none'; "
                   "style-src 'unsafe-inline'; base-uri 'none'; form-action 'none'\">" +
                   data + "</html>";
        SYSTEMTIME t;
        GetLocalTime(&t);
        wchar_t stamp[64];
        swprintf(stamp, 64, L"%04u%02u%02u-%02u%02u%02u-%03u", t.wYear, t.wMonth, t.wDay, t.wHour,
                 t.wMinute, t.wSecond, t.wMilliseconds);
        auto name = wide(role) + (html ? L"-核验报告-" : L"-通信记录-") + stamp +
                    (html ? L".html" : L".json");
        auto path = recordsFolder() / name;
        HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW,
                                  FILE_ATTRIBUTE_NORMAL, nullptr);
        if (file == INVALID_HANDLE_VALUE)
            throw runtime_error("write");
        DWORD written = 0;
        bool ok = WriteFile(file, data.data(), DWORD(data.size()), &written, nullptr) &&
                  written == data.size();
        CloseHandle(file);
        if (!ok) {
            DeleteFileW(path.c_str());
            throw runtime_error("partial");
        }
        sendText("saved " + utf8(name.c_str()));
    } catch (...) {
        sendText("savefail 请检查客户端目录写入权限、空间和文件大小，或缩小导出范围后重试。");
    }
}
