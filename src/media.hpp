#pragma once
// PJMEDIA 从被动采集端口拉取 I420 帧。测试模式生成动态条纹；正常模式读取最新摄像头帧。
extern "C" pjmedia_vid_dev_factory *web_factory(pj_pool_factory *);
extern "C" int read_camera(pjmedia_frame *f, const pjmedia_format *fmt) {
    auto sz = fmt->det.vid.size;
    int w = sz.w, h = sz.h, n = w * h;
    if (!w || !h || w > 1920 || h > 1080 || w % 2 || h % 2 || fmt->id != PJMEDIA_FORMAT_I420 ||
        f->size < size_t(n * 3 / 2))
        return 0;
    auto y = (unsigned char *)f->buf;
    f->size = n * 3 / 2;
    if (testing && !usePreview) {
        int t = captured++;
        for (int j = 0; j < h; j++)
            for (int i = 0; i < w; i++)
                y[j * w + i] = 32 + ((i + t * 4) / 40 % 6) * 35;
        memset(y + n, 100, n / 4);
        memset(y + n + n / 4, 165, n / 4);
    } else {
        lock_guard g(frameLock);
        if (w == W && h == H)
            libyuv::ABGRToI420(camera.data(), W * 4, y, w, y + n, w / 2, y + n + n / 4, w / 2, w,
                               h);
        else {
            array<unsigned char, N * 3 / 2> a;
            auto p = a.data();
            libyuv::ABGRToI420(camera.data(), W * 4, p, W, p + N, W / 2, p + N + N / 4, W / 2, W,
                               H);
            libyuv::I420Scale(p, W, p + N, W / 2, p + N + N / 4, W / 2, W, H, y, w, y + n, w / 2,
                              y + n + n / 4, w / 2, w, h, libyuv::kFilterBilinear);
        }
        captured++;
    }
    return 1;
}
// 视频会议桥交来的缓冲区只在回调内有效，持锁转换后由 UI 线程取出。
static pj_status_t receive(pjmedia_port *, pjmedia_frame *f) {
    if (f->buf && f->size == N * 3 / 2) {
        auto p = (unsigned char *)f->buf;
        lock_guard g(frameLock);
        libyuv::I420ToABGR(p, W, p + N, W / 2, p + N + N / 4, W / 2, remote.data(), 4 * W, W, H);
        frames++;
    }
    return PJ_SUCCESS;
}

// 0 号音频端口对应本机设备。两个方向分别连接，静音只断开上行。
static void media(int id) {
    pjsua_call_info c{};
    if (id != active || pjsua_call_get_info(id, &c))
        return;
    for (unsigned i = 0; i < c.media_cnt; i++) {
        auto &m = c.media[i];
        if (m.status != PJSUA_CALL_MEDIA_ACTIVE)
            continue;
        if (m.type == PJMEDIA_TYPE_AUDIO) {
            slot = m.stream.aud.conf_slot;
            check(pjsua_conf_connect(slot, 0));
            if (!muted)
                check(pjsua_conf_connect(0, slot));
        }
        if (m.type == PJMEDIA_TYPE_VIDEO && m.stream.vid.dec_slot >= 0)
            check(pjsua_vid_conf_connect(m.stream.vid.dec_slot, sink, nullptr));
    }
}
