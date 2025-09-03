#define NOMINMAX
#include <cstdlib>
#include <algorithm>
#include <numeric>
#include <webp/decode.h>
#include <webp/demux.h>
#include "main.hpp"
#include "config.h"
#include "FileHandle.hpp"

INPUT_PLUGIN_TABLE input_plugin {
    .flag = INPUT_PLUGIN_TABLE::FLAG_VIDEO,
    .name = L"WebP File Reader for AviUtl2",
    .filefilter = L"WebP File (*.webp)\0*.webp\0",
    .information = L"WebP File Reader for AviUtl2 r" GIT_REV L" by Mr-Ojii",
    .func_open = func_open,
    .func_close = func_close,
    .func_info_get = func_info_get,
    .func_read_video = func_read_video,
    .func_time_to_frame = func_time_to_frame,
};

extern "C" auto* __stdcall GetInputPluginTable() { return &input_plugin; }

INPUT_HANDLE func_open(LPCWSTR path) {
    FileHandle fh(path);

    if (fh.getHandle() == INVALID_HANDLE_VALUE)
        return nullptr;

    DWORD dwSize = GetFileSize(fh.getHandle(), nullptr);
	if (dwSize == 0xFFFFFFFF) {
        return nullptr;
    }

    input_handler_t* hp = reinterpret_cast<input_handler_t*>(malloc(sizeof(input_handler_t)));
    if (!hp) {
        return nullptr;
    }
    WebPDataInit(&hp->data);

    hp->data.size = dwSize;
    hp->bytes = WebPMalloc(dwSize);
    if (!hp->bytes) {
        WebPFree(hp->bytes);
        return nullptr;
    }
    // hp->data.bytes は const なのでこうする。 const_cast を用いない。
    hp->data.bytes = reinterpret_cast<uint8_t*>(hp->bytes);

    DWORD dwReaded;
    if (!ReadFile(fh.getHandle(), hp->bytes, dwSize, &dwReaded, nullptr) || dwSize != dwReaded) {
        WebPFree(hp->bytes);
        free(hp);
        return nullptr;
    }

    // あってる？
    WebPAnimDecoderOptionsInit(&hp->opt);
    hp->opt.color_mode = MODE_bgrA;
    hp->opt.use_threads = 1;
    hp->dec = WebPAnimDecoderNew(&hp->data, &hp->opt);
    if (!hp->dec) {
        WebPFree(hp->bytes);
        free(hp);
        return nullptr;
    }

    WebPAnimInfo anim_info;
    if (!WebPAnimDecoderGetInfo(hp->dec, &anim_info)) {
        WebPFree(hp->bytes);
        free(hp);
        return nullptr;
    }

    hp->timestamps = reinterpret_cast<double*>(malloc(sizeof(double) * anim_info.frame_count));
    if (!hp->timestamps) {
        WebPFree(hp->bytes);
        free(hp);
        return nullptr;
    }

    // demuxer を用い、長さを
    const WebPDemuxer* demuxer = WebPAnimDecoderGetDemuxer(hp->dec);
    int frame_index = 0;
    WebPIterator iter;
    hp->duration = 0;
    if (WebPDemuxGetFrame(demuxer, 1, &iter)) {
        do {
            hp->timestamps[frame_index++] = hp->duration / 1000.0;
            hp->duration += iter.duration;
        } while (WebPDemuxNextFrame(&iter));
        WebPDemuxReleaseIterator(&iter);
    }
    WebPAnimDecoderReset(hp->dec);

    // ここで BITMAPINFOHEADER と n を set
    hp->n = anim_info.frame_count;
    hp->format = BITMAPINFOHEADER {
        .biSize = sizeof(BITMAPINFOHEADER),
        .biWidth = static_cast<LONG>(anim_info.canvas_width),
        .biHeight = static_cast<LONG>(anim_info.canvas_height),
        .biPlanes = 1,
        .biBitCount = 32,
        .biCompression = BI_RGB,
        .biSizeImage = static_cast<uint32_t>(anim_info.canvas_width * anim_info.canvas_height * 4),
        .biXPelsPerMeter = 0,
        .biYPelsPerMeter = 0,
        .biClrUsed = 0,
        .biClrImportant = 0,
    };

    hp->last_access = -1;

    return hp;
}

bool func_close(INPUT_HANDLE ih) {
    input_handler_t* hp = reinterpret_cast<input_handler_t*>(ih);
    if (hp->dec) {
        WebPAnimDecoderDelete(hp->dec);
        hp->dec = nullptr;
    }
    if (hp->bytes) {
        WebPFree(hp->bytes);
        hp->bytes = nullptr;
        hp->data.size = 0;
        hp->data.bytes = nullptr;
    }
    if (hp->timestamps) {
        free(hp->timestamps);
        hp->timestamps = nullptr;
    }
    if (hp) {
        free(hp);
    }
    return TRUE;
}

bool func_info_get(INPUT_HANDLE ih, INPUT_INFO* iip) {
    input_handler_t* hp = reinterpret_cast<input_handler_t*>(ih);

    iip->flag = INPUT_INFO::FLAG_VIDEO | INPUT_INFO::FLAG_TIME_TO_FRAME;

    iip->n = hp->n;
    iip->format = &hp->format;
    iip->format_size = hp->format.biSize;

    // 互いに素で出す
    iip->rate = hp->n * 1000;
    iip->scale = hp->duration;
    int32_t gcd = std::gcd(iip->scale, iip->rate);
    iip->scale /= gcd;
    iip->rate /= gcd;

    return TRUE;
}

int func_read_video(INPUT_HANDLE ih, int32_t frame, void* buf) {
    input_handler_t* hp = reinterpret_cast<input_handler_t*>(ih);

    // frame は 0-based
    if (hp->last_access >= frame) {
        WebPAnimDecoderReset(hp->dec);
        hp->last_access = -1;
    }
    size_t count = frame - hp->last_access;

    uint8_t* webp_buf;
    int timestamp;
    for (size_t i = 0; i < count; i++) {
        if (!WebPAnimDecoderHasMoreFrames(hp->dec)) {
            // エラー
            return 0;
        }
        hp->last_access++;
        WebPAnimDecoderGetNext(hp->dec, &webp_buf, &timestamp);
    }

    // ボトムアップに
    size_t step = hp->format.biWidth * 4;
    for (size_t i = 0; i < hp->format.biHeight; i++) {
        uint8_t* src = webp_buf + i * step;
        uint8_t* dst = reinterpret_cast<uint8_t*>(buf) + (hp->format.biHeight - i - 1) * step;
        memcpy(dst, src, step);
    }

    return hp->format.biSizeImage;
}

int func_time_to_frame(INPUT_HANDLE ih, double time) {
    input_handler_t* hp = reinterpret_cast<input_handler_t*>(ih);

    int current_frame = std::max(hp->last_access, 0);
    double current_time = hp->timestamps[current_frame];
    if (current_time == time) {
        return current_frame;
    }

    if (time < current_time) {
        for (current_frame--; current_frame >= 0; current_frame--) {
            if (hp->timestamps[current_frame] <= time) {
                current_time = hp->timestamps[current_frame];
                break;
            }
        }
    }

    for (current_frame++; current_frame < hp->n; current_frame++) {
        if (time < hp->timestamps[current_frame]) {
            current_frame = current_frame - 1;
            current_time = hp->timestamps[current_frame];
            break;
        }
    }
    if (current_frame >= hp->n) {
        current_frame = hp->n - 1;
        current_time = hp->timestamps[current_frame];
    }

    return current_frame;
}
