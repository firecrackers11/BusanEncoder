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
    << " -f rawvideo"
    << " -pix_fmt uyvy422"
    << " -s " << width << "x" << height
    << " -r " << fps
    << " -i pipe:0"
    // 하드웨어 인코딩 대신 CPU 인코딩
    << " -c:v libx264"
    << " -pix_fmt yuv420p"
    << " -preset veryfast"
    << " -crf 20"
    << " -g 1"           // GOP 크기를 1로 고정 (모든 프레임이 I-Frame)
    << " -bf 0"          // B-Frame 사용 안 함 (이전 파일은 2였음)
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
    if (!isRunning) return;

    if (ffmpegPipe) {
        fflush(ffmpegPipe);
        pclose(ffmpegPipe);
        ffmpegPipe = nullptr;
    }

    isRunning = false;
    spdlog::error("H264Encoder closed");
}