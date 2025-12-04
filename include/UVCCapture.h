#ifndef UVCCAPTURE_H
#define UVCCAPTURE_H

#include <string>
#include <cstdint>
#include <cstddef>
#include <Frame.h>

// V4L2 버퍼 구조체
struct V4L2Buffer {
    void* start;
    size_t length;
};

class UVCCapture {
public:
    UVCCapture();
    ~UVCCapture();

    // 초기화 및 종료
    bool initialize(const std::string& devicePath,
                   int width = 1920,
                   int height = 1080,
                   double framerate = 50);
    bool start();
    void stop();

    // 프레임 캡처
    Frame* captureFrame();
    void releaseFrame(Frame* frame);

    // 설정 조회
    int getWidth() const { return width; }
    int getHeight() const { return height; }
    double getFramerate() const { return framerate; }
    uint32_t getPixelFormat() const { return pixelFormat; }
    bool isFormatConversionNeeded() const { return needConversion; }
    bool isRunning() const { return running; }

private:
    // V4L2 관련 함수
    bool openDevice(const std::string& devicePath);
    bool setupFormat();
    bool allocateBuffers();
    bool enumerateFormats();
    void cleanup();

    // YUYV -> UYVY 변환 함수
    void convertYUYVtoUYVY(const uint8_t* yuyv_in, uint8_t* uyvy_out, size_t size);

    // ioctl 래퍼 (EINTR 재시도)
    int xioctl(int request, void* arg);

    // 멤버 변수
    int fd;                     // 디바이스 파일 디스크립터
    bool running;               // 스트리밍 상태
    V4L2Buffer* buffers;        // mmap 버퍼 배열
    unsigned int bufferCount;   // 버퍼 개수

    // 비디오 설정
    int width;
    int height;
    double framerate;
    uint32_t pixelFormat;       // 실제 사용되는 V4L2 포맷
    size_t frameSize;           // 프레임 크기 (바이트)
    bool needConversion;        // YUYV->UYVY 변환 필요 여부

    // 통계
    uint32_t frameSequence;     // 프레임 시퀀스 카운터
};

#endif // UVCCAPTURE_H