#pragma once
#include <array>
#include <atomic>
#include <cstring>
#include <iostream>
#include <libyuv.h>
#include <mutex>
#include <pjmedia-videodev/videodev.h>
#include <pjsua-lib/pjsua.h>
#include <stdexcept>
#include <string>
#include <vector>
using namespace std;
static_assert(sizeof(void *) == 8 && sizeof(pj_sock_t) == 8);
constexpr int W = 320, H = 240, N = W * H;
using Pixels = array<unsigned char, N * 4>;
static Pixels camera{}, remote{};
static mutex frameLock, logLock;
static atomic<int> frames{}, captured{};
static atomic<bool> usePreview{false};
static bool testing = false, muted = false;
static int active = -1, account = -1, slot = -1, sink = -1;
static string phase = "idle", peer, uri;
static vector<string> events;
static pjmedia_port display{};
static void emit(string s) {
    lock_guard g(logLock);
    if (events.size() < 120)
        events.push_back(s);
}
static bool check(pj_status_t rc) {
    if (!rc)
        return true;
    char b[256];
    pj_strerror(rc, b, sizeof b);
    emit(string("error ") + b);
    return false;
}
static void must(pj_status_t rc) {
    if (rc) {
        char b[256];
        pj_strerror(rc, b, sizeof b);
        throw runtime_error(b);
    }
}

#include "media.hpp"
#include "signals.hpp"
#include "registration.hpp"
#include "calls.hpp"
// 初始化顺序：创建协议栈、绑定 UDP、注册设备、建立视频会议端口、添加直拨账户。
static void startPhone(string ip, string name, int port, int rtp) {
    must(pjsua_create());
    pjsua_config c;
    pjsua_config_default(&c);
    c.thread_cnt = 0;
    c.max_calls = 4;
    c.cb.on_reg_state = registrationChanged;
    c.cb.on_incoming_call = incoming;
    c.cb.on_call_state = state;
    c.cb.on_call_media_state = media;
    pjsua_logging_config l;
    pjsua_logging_config_default(&l);
    l.cb = logger;
    l.console_level = 4;
    l.msg_logging = PJ_TRUE;
    pjsua_media_config m;
    pjsua_media_config_default(&m);
    m.enable_ice = PJ_FALSE;
    must(pjsua_init(&c, &l, &m));
    pjsua_transport_config t;
    pjsua_transport_config_default(&t);
    t.port = port;
    t.bound_addr = t.public_addr = pj_str(ip.data());
    int transport;
    must(pjsua_transport_create(PJSIP_TRANSPORT_UDP, &t, &transport));
    must(pjsua_start());
    if (testing)
        must(pjsua_set_null_snd_dev());
    must(pjmedia_vid_register_factory(web_factory, nullptr));
    int cap = -1, render = -1;
    for (unsigned i = 0; i < pjsua_vid_dev_count(); i++) {
        pjmedia_vid_dev_info d{};
        must(pjsua_vid_dev_get_info(i, &d));
        if (!strcmp(d.name, "Web camera"))
            cap = i;
        if (!strcmp(d.name, "Null renderer"))
            render = i;
    }
    if (cap < 0 || render < 0)
        throw runtime_error("Video device missing");
    pj_str_t codec = pj_str((char *)"H264");
    must(pjsua_vid_codec_set_priority(&codec, PJMEDIA_CODEC_PRIO_HIGHEST));
    pjmedia_format fmt;
    pjmedia_format_init_video(&fmt, PJMEDIA_FORMAT_I420, W, H, 15, 1);
    pj_str_t label = pj_str((char *)"WebView");
    must(pjmedia_port_info_init2(&display.info, &label, PJMEDIA_SIG_CLASS_PORT_VID('W', 'V'),
                                 PJMEDIA_DIR_DECODING, &fmt));
    display.put_frame = receive;
    must(pjsua_vid_conf_add_port(pjsua_pool_create("web", 4096, 4096), &display, nullptr, &sink));
    uri = "sip:" + name + "@" + ip + ":" + to_string(port);
    pjsua_acc_config a;
    pjsua_acc_config_default(&a);
    a.id = pj_str(uri.data());
    localIp = ip;
    localRtp = rtp;
    udpTransport = transport;
    videoCapture = cap;
    videoRenderer = render;
    configureEndpoint(a);
    must(pjsua_acc_add(&a, PJ_TRUE, &account));
    emit("ready " + uri);
}
static void stopPhone() {
    pjsua_call_hangup_all();
    logout();
    if (sink >= 0)
        pjsua_vid_conf_remove_port(sink);
    pjsua_destroy();
}