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
        // VAAPI 디바이스 초기화
        << " -vaapi_device /dev/dri/renderD128"

        // 입력 설정
        << " -f rawvideo"
        << " -pix_fmt uyvy422"                    // YUYV 입력 포맷
        << " -s " << width << "x" << height
        << " -r " << fps
        << " -i pipe:0"

        // 비디오 코덱 설정 (VAAPI)
        << " -c:v h264_vaapi"

        // GOP 설정
        << " -g 1"                                // GOP 크기 (매 프레임 인코딩)
        << " -forced-idr 1"                       // IDR 프레임 강제

        // VAAPI용 픽셀 포맷 변환 및 하드웨어 업로드
        << " -vf 'format=nv12,hwupload'"

        // 인코딩 품질 설정
        << " -b:v 40M"                          // 비트레이트 5000 Kbps
        << " -compression_level 4"                // 0-7, 낮을수록 빠름
        << " -profile:v high"                     // 프로파일

        << " -f mp4"
        // 출력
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