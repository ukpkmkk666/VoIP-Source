#pragma once
#ifndef _WIN64
#error This build needs Windows x64
#endif
#define PJ_WIN64 1
#define PJMEDIA_HAS_VIDEO 1
// DirectShow 由独立 FFmpeg 进程调用，避免两个后端争用摄像头。见 camera.hpp。
#define PJMEDIA_VIDEO_DEV_HAS_DSHOW 0
#define PJMEDIA_VIDEO_DEV_HAS_NULL 1
#define PJMEDIA_HAS_OPENH264_CODEC 1
#define PJMEDIA_HAS_LIBYUV 1
#define PJMEDIA_AUDIO_DEV_HAS_WMME 1
#define PJMEDIA_AUDIO_DEV_HAS_WASAPI 0
#define PJMEDIA_AUDIO_DEV_HAS_PORTAUDIO 0
#define PJMEDIA_HAS_FFMPEG 0

