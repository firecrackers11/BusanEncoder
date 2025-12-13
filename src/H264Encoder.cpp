#include "H264Encoder.h"
#include <iostream>
#include <sstream>
#include "spdlog/spdlog.h"
#include "spdlog/sinks/rotating_file_sink.h" // 파일 용량 제한 및 순환 저장

H264Encoder::H264Encoder() 
    : ffmpegPipe(nullptr), isRunning(false), 
      width(0), height(0), fps(0) {}

H264Encoder::~H264Encoder() {
    close();
}

bool H264Encoder::initialize(int w, int h, double f, const std::string& outPath) {
    width = w;
    height = h;
    fps = f;
    outputPath = outPath;

    // TsEncodingSettings.cs 기반 FFmpeg 파이프 생성
    // 입력: YUYV (yuyv422), 하드웨어 가속: VAAPI

    std::ostringstream cmd;
    cmd << "ffmpeg -y"
    // ffmpeg 전체 CPU 스레드 1개만 사용
    << " -threads 1"
    // 필터 체인도 1스레드
    << " -filter_threads 1"
    // (선택) 프레임단위로만 스레드 사용 – 일부 코덱에서 의미 있음
    << " -thread_type frame"

    << " -vaapi_device /dev/dri/renderD128"

    << " -f rawvideo"
    << " -pix_fmt uyvy422"
    << " -s " << width << "x" << height
    << " -r " << fps
    << " -i pipe:0"

    << " -c:v h264_vaapi"
    << " -rc_mode CBR"
    << " -b:v 50M"
    << " -maxrate 50M"
    << " -bufsize 50M"
    << " -g 1"
    << " -keyint_min 1"
    << " -bf 0"
    << " -vf 'format=nv12,hwupload'"
    << " -compression_level 1"
    << " -f mp4"
    << " " << outputPath
    << " 2>&1";


    ffmpegPipe = popen(cmd.str().c_str(), "w");

    if (!ffmpegPipe) {
        spdlog::error("Failed to open FFmpeg pipe");
        return false;
    }

    isRunning = true;
    spdlog::error("H264Encoder initialized (VAAPI): ");
    return true;
}

bool H264Encoder::encodeFrame(const uint8_t* data, size_t size) {
    std::lock_guard<std::mutex> lock(encoderMutex);

    if (!isRunning || !ffmpegPipe) {
        return false;
    }

    size_t written = fwrite(data, 1, size, ffmpegPipe);
    if (written != size) {
        spdlog::error("Failed to write frame to FFmpeg");
        return false;
    }

    fflush(ffmpegPipe);
    return true;
}

void H264Encoder::close() {
    std::lock_guard<std::mutex> lock(encoderMutex);

    if (!isRunning) return;

    if (ffmpegPipe) {
        fflush(ffmpegPipe);
        pclose(ffmpegPipe);
        ffmpegPipe = nullptr;
    }

    isRunning = false;
    spdlog::error("H264Encoder closed");
}