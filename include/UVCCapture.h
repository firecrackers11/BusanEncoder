#ifndef UVC_CAPTURE_H
#define UVC_CAPTURE_H

#include "Frame.h"
#include "FramePool.h"
#include <string>
#include <atomic>

/**
 * @brief V4L2를 사용한 UVC 카메라 캡처 클래스
 */
class UVCCapture {
public:
    UVCCapture();
    ~UVCCapture();

    /**
     * @brief 캡처 디바이스 초기화
     * @param devicePath 디바이스 경로 (예: "/dev/video0")
     * @param width 캡처 너비
     * @param height 캡처 높이
     * @param framerate 프레임레이트
     * @param framePool Frame 메모리 풀 (nullptr이면 내부에서 할당)
     * @return 성공 시 true
     */
    bool initialize(const std::string& devicePath,
                   int width, int height, double framerate,
                   FramePool* framePool = nullptr);

    /**
     * @brief 스트리밍 시작
     */
    bool start();

    /**
     * @brief 스트리밍 중지
     */
    void stop();

    /**
     * @brief 프레임 캡처 (논블로킹)
     * @return 캡처된 Frame 포인터 (실패 시 nullptr)
     * @note 반환된 Frame은 반드시 releaseFrame()으로 해제해야 함
     */
    Frame* captureFrame();

    /**
     * @brief Frame을 풀로 반환
     * @param frame 반환할 Frame
     */
    void releaseFrame(Frame* frame);

private:
    // V4L2 버퍼 구조체
    struct V4L2Buffer {
        void* start;
        size_t length;
        V4L2Buffer() : start(nullptr), length(0) {}
    };

    // 디바이스 관련
    int fd;
    std::atomic<bool> running;
    V4L2Buffer* buffers;
    unsigned int bufferCount;

    // 캡처 설정
    int width;
    int height;
    double framerate;
    uint32_t pixelFormat;
    size_t frameSize;
    bool needConversion;

    // 프레임 시퀀스
    uint32_t frameSequence;

    // 메모리 풀
    FramePool* framePool;
    bool ownsFramePool;  // 내부에서 할당한 풀인지 여부

    // V4L2 초기화 함수들
    bool openDevice(const std::string& devicePath);
    bool enumerateFormats();
    bool setupFormat();
    bool allocateBuffers();
    void cleanup();

    // 유틸리티 함수들
    void convertYUYVtoUYVY(const uint8_t* yuyv_in, uint8_t* uyvy_out, size_t size);
    int xioctl(int request, void* arg);
};

#endif // UVC_CAPTURE_H