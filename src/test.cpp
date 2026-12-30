#include "phone.hpp"
#include <windows.h>
int main(int argc, char **argv) {
    if (argc < 3)
        return 2;
    testing = true;
    bool a = string(argv[1]) == "a";
    string mode = argv[2];
    try {
        auto server = getenv("LAB_SERVER");
        auto bind = getenv("LAB_BIND");
        startPhone(server && bind ? bind : "127.0.0.1", a ? "Hxp" : "Zjy", a ? 25172 : 25174,
                   a ? 24200 : 24220);
        if (server) {
            string username = a ? "3001" : "3002";
            auto pw = getenv(a ? "LAB_A" : "LAB_B");
            if (!pw)
                return 7;
            command(string("login ") + server + "\n5060\n" + username + "\n" + username + "\n" +
                    (mode == "bad" ? "invalid" : pw));
            auto deadline = GetTickCount64() + 6000;
            while (!registered && GetTickCount64() < deadline)
                pjsua_handle_events(20);
            if (mode == "bad" || !registered) {
                for (auto &e : events)
                    if (e.rfind("reg ", 0) == 0)
                        cout << e << endl;
                bool ok = mode == "bad" && !registered;
                stopPhone();
                return ok ? 0 : 8;
            }
        }
        // 注册测试通过环境传入临时口令，不在命令行或控制台显示。
        if (mode == "register" || mode == "wrong") {
            auto password = getenv("LAB_TEST_SECRET");
            if (!password)
                return 5;
            command(string("login 127.0.0.1\n25060\n3001\n3001\n") + password);
            bool expected = mode == "register", finished = false;
            auto until = GetTickCount64() + 8000;
            while (GetTickCount64() < until && !finished) {
                pjsua_handle_events(20);
                vector<string> q;
                {
                    lock_guard g(logLock);
                    q.swap(events);
                }
                for (auto &e : q) {
                    if (e.rfind("reg ", 0) == 0)
                        cout << e << endl;
                    if (e.rfind("reg failed", 0) == 0 || e.rfind("reg online", 0) == 0)
                        finished = true;
                }
            }
            bool pass = finished && registered == expected;
            logout();
            for (int i = 0; i < 25; i++)
                pjsua_handle_events(20);
            stopPhone();
            return pass ? 0 : 6;
        }
        auto start = GetTickCount64();
        bool dialed = false, done = false;
        while (GetTickCount64() - start < 12500) {
            pjsua_handle_events(10);
            auto ms = GetTickCount64() - start;
            if (a && !dialed && ms > 600) {
                if (server)
                    command("proxy 3002");
                else
                    command("call sip:Zjy@127.0.0.1:25174");
                dialed = true;
            }
            if (!done && ms > 1500) {
                if (a && phase == "ring" && mode == "cancel") {
                    command("end");
                    done = true;
                }
                if (!a && phase == "incoming" && mode != "cancel") {
                    command(mode == "reject" ? "reject" : "answer");
                    done = true;
                }
            }
            if (a && phase == "live" && ms > 5300 && !done) {
                cout << stats() << endl;
                command("end");
                done = true;
            }
            static int tick = -1;
            if (phase == "live" && int(ms / 500) != tick) {
                tick = ms / 500;
                cout << stats() << endl;
            }
            vector<string> q;
            {
                lock_guard g(logLock);
                q.swap(events);
            }
            for (auto &e : q) {
                cout << e << endl;
                if (e.rfind("end ", 0) == 0) {
                    for (int i = 0; i < 40; i++)
                        pjsua_handle_events(10);
                    stopPhone();
                    return 0;
                }
            }
        }
        stopPhone();
        return 3;
    } catch (exception &e) {
        cerr << e.what() << endl;
        return 4;
    }
}