#ifndef H264_ENCODER_H
#define H264_ENCODER_H

#include <string>
#include <cstdint>
#include <cstddef>
#include <mutex>

class H264Encoder {
public:
    H264Encoder();
    ~H264Encoder();
    
    bool initialize(int width, int height, double fps, const std::string& outputPath);
    bool encodeFrame(const uint8_t* data, size_t size);
    void close();
    
private:
    FILE* ffmpegPipe;
    bool isRunning;
    
    int width;
    int height;
    double fps;
    std::string outputPath;
    std::mutex encoderMutex;
};

#endif // H264_ENCODER_H
