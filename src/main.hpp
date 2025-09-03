#pragma once
#include <windows.h>
#include <webp/demux.h>
#include "input2.h"

INPUT_HANDLE func_open(LPCWSTR);
bool func_close(INPUT_HANDLE);
bool func_info_get(INPUT_HANDLE, INPUT_INFO*);
int func_read_video(INPUT_HANDLE, int32_t, void*);
int func_time_to_frame(INPUT_HANDLE ih, double time);

typedef struct {
    void* bytes;
    BITMAPINFOHEADER format;
    int32_t n;
    int32_t last_access;
    int32_t duration;
    double* timestamps;

    WebPData data;
    WebPAnimDecoder* dec;
    WebPAnimDecoderOptions opt;
} input_handler_t;
