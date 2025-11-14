#include "H264Encoder.h"
#include <iostream>
#include <sstream>

H264Encoder::H264Encoder() 
    : ffmpegPipe(nullptr), isRunning(false), 
      width(0), height(0), fps(0) {}

H264Encoder::~H264Encoder() {
    close();
}

bool H264Encoder::initialize(int w, int h, int f, const std::string& outPath) {
    width = w;
    height = h;
    fps = f;
    outputPath = outPath;
    
    // TODO: FFmpeg 파이프 생성
    // ffmpeg -f rawvideo -pixel_format rgb24 -video_size 1920x1080 -framerate 30 
    //        -i pipe:0 -c:v h264_qsv -preset fast -b:v 5M output.mp4
    
    std::ostringstream cmd;
    cmd << "ffmpeg -f rawvideo -pixel_format rgb24"
        << " -video_size " << width << "x" << height
        << " -framerate " << fps
        << " -i pipe:0"
        << " -c:v h264_qsv"
        << " -preset fast"
        << " -b:v 5M"
        << " " << outputPath
        << " 2>&1";  // stderr도 캡처
    
    ffmpegPipe = popen(cmd.str().c_str(), "w");
    
    if (!ffmpegPipe) {
        std::cerr << "Failed to open FFmpeg pipe" << std::endl;
        return false;
    }
    
    isRunning = true;
    std::cout << "H264Encoder initialized: " << outputPath << std::endl;
    return true;
}

bool H264Encoder::encodeFrame(const uint8_t* data, size_t size) {
    if (!isRunning || !ffmpegPipe) {
        return false;
    }
    
    size_t written = fwrite(data, 1, size, ffmpegPipe);
    if (written != size) {
        std::cerr << "Failed to write frame to FFmpeg" << std::endl;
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
    std::cout << "H264Encoder closed" << std::endl;
}
