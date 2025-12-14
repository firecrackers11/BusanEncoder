#ifndef FRAME_H
#define FRAME_H

#include <cstdint>
#include <cstddef>
#include <string>

struct Frame {
    uint8_t* data;          // 프레임 데이터 (UYVY 포맷)
    size_t dataSize;        // 데이터 크기 (바이트)
    int width;              // 프레임 너비
    int height;             // 프레임 높이
    uint32_t pixelFormat;   // V4L2 픽셀 포맷 (V4L2_PIX_FMT_*)
    uint64_t timestamp;     // 타임스탬프 (마이크로초)
    uint32_t sequence;      // 시퀀스 번호

    Frame() : data(nullptr), dataSize(0), width(0), height(0),
              pixelFormat(0), timestamp(0), sequence(0) {}
};

struct Command {
    enum Type { 
        START_GAME, 
        STOP_GAME,
        RESET_GAME,
        START_RECORDING, 
        STOP_RECORDING,
        UPDATE_CORNER,
        UPDATE_LAP_TEXT,
        UPDATE_LAST200M,
        UPDATE_ROUND_INFO,
        SHUTDOWN 
    };
    Type type;
    int round;
    int lap;
    int corner;
    std::string text_data;
    std::string date;
    std::string recording_file_name;
};

struct EncodingFrame {
    uint8_t* data;
    size_t size;
};

struct NDIFrame {
    uint8_t* data;
    size_t size;
    int width;
    int height;
};

#endif // FRAME_H
