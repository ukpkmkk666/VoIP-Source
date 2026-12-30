#pragma once
#include <regex>
#include <sstream>
// 直拨账户始终保留。代理模式使用独立账户，注销不能破坏直拨。
static int registrar = -1;
static bool registered = false;
static string domain, localIp;
static int localRtp, videoCapture, videoRenderer, udpTransport;

static void configureEndpoint(pjsua_acc_config &a) {
    a.transport_id = udpTransport;
    a.rtp_cfg.port = localRtp;
    a.rtp_cfg.bound_addr = a.rtp_cfg.public_addr = pj_str(localIp.data());
    a.vid_cap_dev = videoCapture;
    a.vid_rend_dev = videoRenderer;
    a.vid_out_auto_transmit = PJ_TRUE;
    a.vid_in_auto_show = PJ_FALSE;
}

// PJSIP 自行处理 Digest 挑战及定期续约。只有成功且有效期非零才可拨号。
static void registrationChanged(int id) {
    if (id != registrar)
        return;
    pjsua_acc_info info{};
    if (!check(pjsua_acc_get_info(id, &info)))
        return;
    registered = info.status == 200 && info.expires > 0 && info.expires != unsigned(-1);
    if (registered)
        emit("reg online " + to_string(info.expires));
    else if (info.status == 200)
        emit("reg offline 已注销");
    else if (info.status == 401 || info.status == 403)
        emit("reg failed 认证失败，请检查用户名和密码");
    else
        emit("reg failed 注册失败，请检查服务器和网络 (" + to_string(info.status) + ")");
}
static void logout() {
    if (registrar >= 0) {
        int old = registrar;
        registrar = -1;
        registered = false;
        // 删除已注册账户时，PJSUA 发起 Expires: 0 的注销事务。
        check(pjsua_acc_del(old));
    }
    emit("reg offline 未注册");
}
static bool validUser(const string &v) {
    return regex_match(v, regex("[A-Za-z0-9_.-]{1,48}"));
}
// 从 WebView2 收到按行分隔的字段。密码不进入 URI、日志或本地存储。
static void login(const string &fields) {
    istringstream input(fields);
    string host, port, user, auth, password;
    getline(input, host);
    getline(input, port);
    getline(input, user);
    getline(input, auth);
    getline(input, password);
    if (auth.empty())
        auth = user;
    if (!regex_match(host, regex("[A-Za-z0-9.-]{1,128}")) ||
        !regex_match(port, regex("[0-9]{1,5}")) || stoi(port) < 1 || stoi(port) > 65535 ||
        !validUser(user) || !validUser(auth) || password.empty() || password.size() > 128) {
        emit("reg failed 请检查地址、端口、账号及密码");
        return;
    }
    logout();
    domain = host + ":" + port;
    string id = "sip:" + user + "@" + domain, server = "sip:" + domain;
    pjsua_acc_config cfg;
    pjsua_acc_config_default(&cfg);
    configureEndpoint(cfg);
    cfg.id = pj_str(id.data());
    cfg.reg_uri = pj_str(server.data());
    cfg.register_on_acc_add = PJ_FALSE;
    cfg.reg_timeout = 300;
    cfg.reg_retry_interval = 0;
    // Docker 网桥可能改写来源地址。实验使用局域网直达的 Contact。
    cfg.allow_contact_rewrite = PJ_FALSE;
    cfg.cred_count = 1;
    auto &cred = cfg.cred_info[0];
    cred.realm = pj_str((char *)"*");
    cred.scheme = pj_str((char *)"Digest");
    cred.username = pj_str(auth.data());
    cred.data_type = PJSIP_CRED_DATA_PLAIN_PASSWD;
    cred.data = pj_str(password.data());
    auto rc = pjsua_acc_add(&cfg, PJ_FALSE, &registrar);
    fill(password.begin(), password.end(), 0);
    emit("reg pending 注册中");
    if (!check(rc) || !check(pjsua_acc_set_registration(registrar, PJ_TRUE))) {
        logout();
        emit("reg failed 无法发送注册请求");
    }
}