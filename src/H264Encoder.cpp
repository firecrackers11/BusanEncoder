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

    // 입력 설정 (기존 동일)
    << " -f rawvideo"
    << " -pix_fmt uyvy422"
    << " -s " << width << "x" << height
    << " -r " << fps
    << " -i pipe:0"

    // 비디오 코덱 설정 (VAAPI)
    << " -c:v h264_vaapi"

    // [요구사항 유지] GOP 1 설정
    << " -g 1"
    << " -forced-idr 1"        // 매 프레임을 완벽한 독립 프레임(IDR)으로 만듦

    // 필터 및 하드웨어 업로드
    << " -vf 'format=nv12,hwupload'"

    // [핵심 변경] 비트레이트(-b:v) 제거하고 화질 고정(CQP) 사용
    << " -rc_mode 1"           // 1 = CQP 모드 (Constant Quantization Parameter)
    << " -qp 18"               // 화질 값 (18~23 추천). 낮을수록 고화질/대용량.
                               // GOP 1에서는 20 정도가 적당하며, 더 선명함을 원하면 18로 내리세요.

    // 기타 설정
    << " -compression_level 4" // 인코딩 속도/효율 균형
    << " -profile:v high"

    // 출력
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