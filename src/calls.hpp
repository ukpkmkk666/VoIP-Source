#pragma once
// 回调只推进当前通话，迟到的其他呼叫事件不应覆盖界面。
static void state(int id, pjsip_event *) {
    pjsua_call_info c{};
    if (pjsua_call_get_info(id, &c) || (active != -1 && id != active))
        return;
    if (active == -1 && c.role == PJSIP_ROLE_UAS)
        return;
    active = id;
    peer.assign(c.remote_info.ptr, c.remote_info.slen);
    if (c.state == PJSIP_INV_STATE_DISCONNECTED) {
        emit("end " + to_string(c.last_status));
        phase = "idle";
        active = slot = -1;
        muted = false;
    } else if (c.state == PJSIP_INV_STATE_CONFIRMED)
        phase = "live";
    else if (c.state == PJSIP_INV_STATE_CONNECTING)
        phase = "connecting";
    else if (c.role == PJSIP_ROLE_UAC)
        phase = c.last_status == 180 ? "ring" : "dial";
    emit("state " + phase + " " + peer);
}
// 已有呼叫时返回 486；空闲则先发 180，等待用户接听。
static void incoming(int, int id, pjsip_rx_data *) {
    if (active != -1) {
        pjsua_call_answer(id, 486, nullptr, nullptr);
        return;
    }
    active = id;
    phase = "incoming";
    state(id, nullptr);
    check(pjsua_call_answer(id, 180, nullptr, nullptr));
}
static void command(string s) {
    if (active < 0 && s.rfind("login ", 0) == 0) {
        login(s.substr(6));
        return;
    }
    if (active < 0 && s == "logout") {
        logout();
        return;
    }
    int route = account;
    if (s.rfind("proxy ", 0) == 0) {
        string number = s.substr(6);
        if (!registered || !validUser(number)) {
            emit("error 请先注册并填写对端分机号");
            return;
        }
        route = registrar;
        s = "call sip:" + number + "@" + domain;
    }
    pjsua_call_setting opt;
    pjsua_call_setting_default(&opt);
    opt.aud_cnt = opt.vid_cnt = 1;
    opt.txt_cnt = 0;
    if (active < 0 && s.rfind("call ", 0) == 0) {
        string to = s.substr(5);
        if (to.size() > 150 || to.find_first_of("\r\n \t") != string::npos || to.rfind("sip:", 0) ||
            pjsua_verify_sip_url(to.data()) || to == uri) {
            emit("error 请检查对端 SIP 地址");
            return;
        }
        auto dest = pj_str(to.data());
        int id;
        if (check(pjsua_call_make_call(route, &dest, &opt, nullptr, nullptr, &id)))
            active = id;
    } else if (active >= 0) {
        if (s == "answer" && phase == "incoming")
            check(pjsua_call_answer2(active, &opt, 200, nullptr, nullptr));
        if (s == "reject" && phase == "incoming")
            check(pjsua_call_answer(active, 486, nullptr, nullptr));
        // 振铃时取消与通话后挂断共用接口，PJSIP 根据事务状态选择 CANCEL 或 BYE。
        if (s == "end")
            check(pjsua_call_hangup(active, 0, nullptr, nullptr));
        if (s == "mute" && slot >= 0 &&
            check(muted ? pjsua_conf_connect(0, slot) : pjsua_conf_disconnect(0, slot))) {
            muted = !muted;
            emit(muted ? "mute 1" : "mute 0");
        }
    }
}
