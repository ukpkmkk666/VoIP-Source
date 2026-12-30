#pragma once
// 将栈日志中的 SIP 消息转发到前端，不记录配置命令。
static void logger(int, const char *data, int len) {
    string s(data, len);
    auto pos = s.find(" bytes ");
    if (pos == string::npos)
        return;
    auto start = s.find('\n', pos);
    if (start == string::npos)
        return;
    auto msg = s.substr(start + 1);
    if (msg.find("SIP/2.0") != string::npos)
        emit(string("sip ") + (s.find("TX ") != string::npos ? "TX " : "RX ") + msg);
}

// 分别读取音频和视频 RTCP 统计。附带当前流的编码名与 RTP 负载号。
static string stats() {
    pjsua_call_info c{};
    string result = "stats";
    if (active < 0 || pjsua_call_get_info(active, &c))
        return "";
    string codecs;
    for (int type : {PJMEDIA_TYPE_AUDIO, PJMEDIA_TYPE_VIDEO}) {
        unsigned tx = 0, rx = 0;
        string selected = "-";
        for (unsigned i = 0; i < c.media_cnt; i++)
            if (c.media[i].type == type && c.media[i].status == PJSUA_CALL_MEDIA_ACTIVE) {
                pjsua_stream_info info{};
                if (!pjsua_call_get_stream_info(active, i, &info)) {
                    auto fmt = type == PJMEDIA_TYPE_AUDIO ? info.info.aud.fmt.encoding_name
                                                          : info.info.vid.codec_info.encoding_name;
                    selected = string(fmt.ptr, fmt.slen) + "/" +
                               to_string(type == PJMEDIA_TYPE_AUDIO ? info.info.aud.tx_pt
                                                                    : info.info.vid.tx_pt);
                }
                pjsua_stream_stat st{};
                if (!pjsua_call_get_stream_stat(active, i, &st)) {
                    tx = st.rtcp.tx.pkt;
                    rx = st.rtcp.rx.pkt;
                }
            }
        codecs += " " + selected;
        result += " " + to_string(tx) + " " + to_string(rx);
    }
    return result + " " + to_string(frames.load()) + " " + to_string(captured.load()) + codecs +
           " " + string(c.call_id.ptr, c.call_id.slen);
}
