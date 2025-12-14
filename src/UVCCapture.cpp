#include "UVCCapture.h"
#include <iostream>
#include <cstring>
#include <stdexcept>

// V4L2 관련 헤더
#include <fcntl.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <linux/videodev2.h>
#include <errno.h>
#include <chrono> // 상단에 추가
#include <iomanip> // 상단에 추가
#include <spdlog/spdlog.h>
#include <sys/select.h> // select 함수를 위해 추가

// ============================================================================
// 생성자 및 소멸자
// ============================================================================

UVCCapture::UVCCapture()
    : fd(-1), running(false), buffers(nullptr), bufferCount(0),
      width(1920), height(1080), framerate(50),
      pixelFormat(V4L2_PIX_FMT_YUYV), frameSize(0),
      needConversion(true), frameSequence(0),
      framePool(nullptr), ownsFramePool(false) {
}

UVCCapture::~UVCCapture() {
    stop();

    // 내부에서 할당한 풀이면 해제
    if (ownsFramePool && framePool) {
        delete framePool;
        framePool = nullptr;
    }
}

// ============================================================================
// Public 메서드
// ============================================================================

bool UVCCapture::initialize(const std::string& devicePath,
                            int width, int height, double framerate,
                            FramePool* framePool) {
    try {
        this->width = width;
        this->height = height;
        this->framerate = framerate;

        std::cout << "[UVCCapture] Initializing device: " << devicePath << std::endl;

        // 1. 디바이스 열기
        if (!openDevice(devicePath)) {
            return false;
        }

        // 2. 지원 포맷 나열
        enumerateFormats();

        // 3. 포맷 설정
        if (!setupFormat()) {
            cleanup();
            return false;
        }

        // 4. 버퍼 할당
        if (!allocateBuffers()) {
            cleanup();
            return false;
        }

        // 5. FramePool 설정
        if (framePool) {
            // 외부에서 제공된 풀 사용
            this->framePool = framePool;
            this->ownsFramePool = false;
            std::cout << "[UVCCapture] Using external frame pool" << std::endl;
        } else {
            // 내부에서 풀 생성 (기본 10개)
            this->framePool = new FramePool(10, this->width, this->height, frameSize);
            this->ownsFramePool = true;
            std::cout << "[UVCCapture] Created internal frame pool" << std::endl;
        }

        std::cout << "[UVCCapture] Initialization complete" << std::endl;
        std::cout << "  Resolution: " << this->width << "x" << this->height << std::endl;
        std::cout << "  Framerate: " << this->framerate << " fps" << std::endl;
        std::cout << "  Frame size: " << frameSize << " bytes" << std::endl;
        std::cout << "  Conversion needed: " << (needConversion ? "YES (YUYV->UYVY)" : "NO") << std::endl;

        return true;

    } catch (const std::exception& e) {
        std::cerr << "[UVCCapture] Initialization failed: " << e.what() << std::endl;
        cleanup();
        return false;
    }
}

bool UVCCapture::start() {
    if (fd < 0) {
        std::cerr << "[UVCCapture] Device not initialized" << std::endl;
        return false;
    }

    if (running) {
        std::cout << "[UVCCapture] Already running" << std::endl;
        return true;
    }

    try {
        // 모든 버퍼를 큐에 넣기
        for (unsigned int i = 0; i < bufferCount; ++i) {
            v4l2_buffer buf;
            memset(&buf, 0, sizeof(buf));
            buf.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
            buf.memory = V4L2_MEMORY_MMAP;
            buf.index = i;

            if (xioctl(VIDIOC_QBUF, &buf) < 0) {
                throw std::runtime_error("VIDIOC_QBUF failed during start");
            }
        }

        // 스트리밍 시작
        v4l2_buf_type type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
        if (xioctl(VIDIOC_STREAMON, &type) < 0) {
            throw std::runtime_error("VIDIOC_STREAMON failed");
        }

        running = true;
        frameSequence = 0;
        std::cout << "[UVCCapture] Streaming started" << std::endl;
        return true;

    } catch (const std::exception& e) {
        std::cerr << "[UVCCapture] Start failed: " << e.what() << std::endl;
        return false;
    }
}

void UVCCapture::stop() {
    if (!running) return;

    std::cout << "[UVCCapture] Stopping stream..." << std::endl;

    // 스트리밍 중지
    if (fd >= 0) {
        v4l2_buf_type type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
        xioctl(VIDIOC_STREAMOFF, &type);
    }

    running = false;
    cleanup();

    std::cout << "[UVCCapture] Stopped" << std::endl;
}

Frame* UVCCapture::captureFrame() {
    if (!running) {
        std::cerr << "[UVCCapture] Not running" << std::endl;
        return nullptr;
    }

    // 시간 측정을 위한 정적 변수들
    static auto lastTime = std::chrono::steady_clock::now();
    static int logCounter = 0;
    static double minInterval = 1000.0;
    static double maxInterval = 0.0;
    static double sumInterval = 0.0;

    if (!framePool) {
        std::cerr << "[UVCCapture] Frame pool not initialized" << std::endl;
        return nullptr;
    }

    // ============================================================================
    // [핵심 수정] select를 사용하여 데이터가 올 때까지 대기 (CPU 절약)
    // ============================================================================
    fd_set fds;
    FD_ZERO(&fds);
    FD_SET(fd, &fds);

    // 타임아웃 2초 (카메라 연결 끊김 감지용)
    struct timeval tv;
    tv.tv_sec = 2;
    tv.tv_usec = 0;

    // fd가 읽기 가능해질 때까지(데이터가 올 때까지) 여기서 스레드가 멈춤(Block)
    // CPU를 전혀 사용하지 않음!
    int r = select(fd + 1, &fds, NULL, NULL, &tv);

    if (r == -1) {
        // 에러 발생 (인터럽트 등)
        if (errno == EINTR) return nullptr;
        std::cerr << "[UVCCapture] select error " << errno << std::endl;
        return nullptr;
    }
    if (r == 0) {
        // 타임아웃 (2초 동안 데이터 안 옴)
        std::cerr << "[UVCCapture] select timeout" << std::endl;
        return nullptr;
    }

    try {
        // 1. V4L2 버퍼 dequeue
        v4l2_buffer buf;
        memset(&buf, 0, sizeof(buf));
        buf.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
        buf.memory = V4L2_MEMORY_MMAP;

        if (xioctl(VIDIOC_DQBUF, &buf) < 0) {
            if (errno == EAGAIN) {
                // 프레임이 아직 준비되지 않음
                return nullptr;
            }
            throw std::runtime_error("VIDIOC_DQBUF failed");
        }


        // [측정 포인트 2] 데이터 도착 직후 시간 측정
        auto now = std::chrono::steady_clock::now();

        // 지난 프레임과의 시간차 (밀리초 단위)
        std::chrono::duration<double, std::milli> diff = now - lastTime;
        double intervalMs = diff.count();
        lastTime = now;

        // 통계 집계 (처음 몇 프레임은 제외)
        if (frameSequence > 10) {
            if (intervalMs < minInterval) minInterval = intervalMs;
            if (intervalMs > maxInterval) maxInterval = intervalMs;
            sumInterval += intervalMs;
            logCounter++;

            // [수정] 하드코딩된 60 대신, 현재 설정된 framerate를 기준으로 로그 주기 결정
            // 예: 50fps면 50프레임마다(1초), 59.94fps면 59프레임마다(약 1초) 출력
            int logThreshold = (framerate > 0) ? (int)framerate : 60;

            if (logCounter >= logThreshold) {
                double avgInterval = sumInterval / logCounter;
                double expectedInterval = (framerate > 0) ? (1000.0 / framerate) : 16.67;
                // 허용 오차: 기대 간격의 +/- 20% 또는 고정값 3ms 등 (여기서는 3ms 적용)
                // 50fps: 17ms ~ 23ms 허용
                // 59.94fps: 13.6ms ~ 19.6ms 허용
                double tolerance = 3.0; // 3ms 정도의 지터는 허용

                bool isUnstable = (maxInterval > (expectedInterval + tolerance)) ||
                                  (minInterval < (expectedInterval - tolerance));

                // [변경] spdlog 포맷팅 적용 ({:.2f} 등 사용)
                if (isUnstable) {
                    spdlog::warn("[Hardware Check] UNSTABLE -> Jitter detected! (Target: {:.2f}ms) | Avg: {:.2f}ms | Min: {:.2f}ms | Max: {:.2f}ms",
                        expectedInterval, avgInterval, minInterval, maxInterval);
                } else {
                    //spdlog::info("[Hardware Check] STABLE | Avg: {:.2f}ms | Min: {:.2f}ms | Max: {:.2f}ms",
                    //    avgInterval, minInterval, maxInterval);
                }

                if (maxInterval > (expectedInterval + tolerance) ||
                    minInterval < (expectedInterval - tolerance)) {
                    spdlog::warn(" [UNSTABLE] -> Jitter detected! (Target: {:.2f}ms)", expectedInterval);
                    } else {
                        //std::cout << " [STABLE]";
                    }

                // 초기화
                minInterval = 1000.0;
                maxInterval = 0.0;
                sumInterval = 0.0;
                logCounter = 0;
            }
        }

        // 2. 풀에서 사용 가능한 Frame 획득 (타임아웃 없음)
        Frame* frame = framePool->acquire(0);
        if (!frame) {
            // 풀에 사용 가능한 Frame이 없음 - V4L2 버퍼를 다시 큐에 넣고 nullptr 반환
            std::cerr << "[UVCCapture] Frame pool exhausted, dropping frame" << std::endl;
            xioctl(VIDIOC_QBUF, &buf);
            return nullptr;
        }

        // 3. Frame 메타데이터 업데이트
        frame->pixelFormat = pixelFormat;
        frame->timestamp = buf.timestamp.tv_sec * 1000000ULL + buf.timestamp.tv_usec;
        frame->sequence = frameSequence++;

        // 디버그: 첫 10개 프레임의 크기 확인
        if (frameSequence <= 10) {
            std::cout << "[UVCCapture] Frame " << frameSequence
                      << ": dataSize=" << frame->dataSize
                      << ", buf.bytesused=" << buf.bytesused << std::endl;
        }

        // 4. 데이터 복사
        const uint8_t* srcData = (const uint8_t*)buffers[buf.index].start;

        // 포맷 변환이 필요한 경우 (YUYV -> UYVY)
        if (needConversion && pixelFormat == V4L2_PIX_FMT_YUYV) {
            convertYUYVtoUYVY(srcData, frame->data, frame->dataSize);
        }
        else {
            // 직접 복사
            memcpy(frame->data, srcData, frame->dataSize);
        }

        // 5. V4L2 버퍼를 즉시 다시 큐에 넣기 (중요!)
        // 이렇게 해야 캡처 카드가 계속 프레임을 캡처할 수 있습니다
        if (xioctl(VIDIOC_QBUF, &buf) < 0) {
            // 실패 시 Frame을 풀로 반환하고 nullptr 반환
            std::cerr << "[UVCCapture] VIDIOC_QBUF failed (requeue)" << std::endl;
            framePool->release(frame);
            throw std::runtime_error("VIDIOC_QBUF failed (requeue)");
        }

        return frame;

    } catch (const std::exception& e) {
        std::cerr << "[UVCCapture] Capture failed: " << e.what() << std::endl;
        return nullptr;
    }
}

void UVCCapture::releaseFrame(Frame* frame) {
    if (frame && framePool) {
        // Frame을 풀로 반환 (메모리 해제 대신)
        framePool->release(frame);
    }
}

// ============================================================================
// Private 메서드 - V4L2 초기화
// ============================================================================

bool UVCCapture::openDevice(const std::string& devicePath) {
    // 디바이스 열기 (블로킹 모드)
    fd = open(devicePath.c_str(), O_RDWR);
    if (fd < 0) {
        std::cerr << "[UVCCapture] Cannot open device: " << devicePath << std::endl;
        std::cerr << "  Error: " << strerror(errno) << std::endl;
        return false;
    }

    // 디바이스 capability 확인
    v4l2_capability cap;
    if (xioctl(VIDIOC_QUERYCAP, &cap) < 0) {
        std::cerr << "[UVCCapture] VIDIOC_QUERYCAP failed" << std::endl;
        close(fd);
        fd = -1;
        return false;
    }

    // Video capture 및 streaming 지원 확인
    if (!(cap.capabilities & V4L2_CAP_VIDEO_CAPTURE)) {
        std::cerr << "[UVCCapture] Device does not support video capture" << std::endl;
        close(fd);
        fd = -1;
        return false;
    }

    if (!(cap.capabilities & V4L2_CAP_STREAMING)) {
        std::cerr << "[UVCCapture] Device does not support streaming" << std::endl;
        close(fd);
        fd = -1;
        return false;
    }

    std::cout << "[UVCCapture] Device: " << cap.card << std::endl;
    std::cout << "[UVCCapture] Driver: " << cap.driver << std::endl;

    return true;
}

bool UVCCapture::enumerateFormats() {
    std::cout << "[UVCCapture] Supported formats:" << std::endl;

    v4l2_fmtdesc fmtdesc;
    memset(&fmtdesc, 0, sizeof(fmtdesc));
    fmtdesc.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;

    bool uyvySupported = false;
    bool yuyvSupported = false;

    for (fmtdesc.index = 0; ; fmtdesc.index++) {
        if (xioctl(VIDIOC_ENUM_FMT, &fmtdesc) < 0) {
            break;
        }

        char fourcc[5] = {0};
        memcpy(fourcc, &fmtdesc.pixelformat, 4);
        std::cout << "  [" << fmtdesc.index << "] " << fmtdesc.description
                  << " (FourCC: " << fourcc << ")" << std::endl;

        if (fmtdesc.pixelformat == V4L2_PIX_FMT_UYVY) {
            uyvySupported = true;
            std::cout << "      → UYVY supported!" << std::endl;
        }
        if (fmtdesc.pixelformat == V4L2_PIX_FMT_YUYV) {
            yuyvSupported = true;
        }
    }

    return true;
}

bool UVCCapture::setupFormat() {
    v4l2_format fmt;
    memset(&fmt, 0, sizeof(fmt));
    fmt.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
    fmt.fmt.pix.width = width;
    fmt.fmt.pix.height = height;
    fmt.fmt.pix.field = V4L2_FIELD_NONE;  // Progressive

    // 먼저 UYVY 시도 (변환 불필요)
    std::cout << "[UVCCapture] Trying to set UYVY format..." << std::endl;
    fmt.fmt.pix.pixelformat = V4L2_PIX_FMT_UYVY;

    if (xioctl(VIDIOC_S_FMT, &fmt) >= 0 &&
        fmt.fmt.pix.pixelformat == V4L2_PIX_FMT_UYVY) {
        std::cout << "[UVCCapture] ✓ Using native UYVY format" << std::endl;
        pixelFormat = V4L2_PIX_FMT_UYVY;
        needConversion = false;
    } else {
        // UYVY 실패 시 YUYV로 폴백
        std::cout << "[UVCCapture] UYVY not available, using YUYV" << std::endl;
        fmt.fmt.pix.pixelformat = V4L2_PIX_FMT_YUYV;

        if (xioctl(VIDIOC_S_FMT, &fmt) < 0) {
            std::cerr << "[UVCCapture] VIDIOC_S_FMT failed" << std::endl;
            return false;
        }

        pixelFormat = V4L2_PIX_FMT_YUYV;
        needConversion = true;
    }

    // 실제 설정된 해상도 확인
    if (fmt.fmt.pix.width != (uint32_t)width || fmt.fmt.pix.height != (uint32_t)height) {
        std::cout << "[UVCCapture] Resolution adjusted to "
                  << fmt.fmt.pix.width << "x" << fmt.fmt.pix.height << std::endl;
        width = fmt.fmt.pix.width;
        height = fmt.fmt.pix.height;
    }

    frameSize = fmt.fmt.pix.sizeimage;

    // 픽셀 포맷 출력
    char fourcc[5] = {0};
    memcpy(fourcc, &fmt.fmt.pix.pixelformat, 4);
    std::cout << "[UVCCapture] Pixel format: " << fourcc << std::endl;

    // 프레임레이트 설정
    v4l2_streamparm parm;
    memset(&parm, 0, sizeof(parm));
    parm.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;

    if (xioctl(VIDIOC_G_PARM, &parm) >= 0) {
        if (parm.parm.capture.capability & V4L2_CAP_TIMEPERFRAME) {
            parm.parm.capture.timeperframe.numerator = 1;
            parm.parm.capture.timeperframe.denominator = framerate;

            if (xioctl(VIDIOC_S_PARM, &parm) >= 0) {
                framerate = parm.parm.capture.timeperframe.denominator /
                           parm.parm.capture.timeperframe.numerator;
                std::cout << "[UVCCapture] Framerate set to: " << framerate << " fps" << std::endl;
            }
        }
    }

    return true;
}

bool UVCCapture::allocateBuffers() {
    // 버퍼 요청
    v4l2_requestbuffers req;
    memset(&req, 0, sizeof(req));
    req.count = 20;  // 4개 버퍼 요청
    req.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
    req.memory = V4L2_MEMORY_MMAP;

    if (xioctl(VIDIOC_REQBUFS, &req) < 0) {
        std::cerr << "[UVCCapture] VIDIOC_REQBUFS failed" << std::endl;
        return false;
    }

    if (req.count < 2) {
        std::cerr << "[UVCCapture] Insufficient buffer memory" << std::endl;
        return false;
    }

    std::cout << "[UVCCapture] Allocated " << req.count << " V4L2 buffers" << std::endl;

    // 버퍼 배열 할당
    buffers = new V4L2Buffer[req.count];
    bufferCount = req.count;

    // 각 버퍼를 mmap으로 매핑
    for (unsigned int i = 0; i < bufferCount; ++i) {
        v4l2_buffer buf;
        memset(&buf, 0, sizeof(buf));
        buf.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
        buf.memory = V4L2_MEMORY_MMAP;
        buf.index = i;

        if (xioctl(VIDIOC_QUERYBUF, &buf) < 0) {
            std::cerr << "[UVCCapture] VIDIOC_QUERYBUF failed for buffer " << i << std::endl;
            return false;
        }

        buffers[i].length = buf.length;
        buffers[i].start = mmap(NULL, buf.length,
                               PROT_READ | PROT_WRITE,
                               MAP_SHARED,
                               fd, buf.m.offset);

        if (MAP_FAILED == buffers[i].start) {
            std::cerr << "[UVCCapture] mmap failed for buffer " << i << std::endl;
            return false;
        }
    }

    return true;
}

void UVCCapture::cleanup() {
    // 버퍼 해제
    if (buffers) {
        for (unsigned int i = 0; i < bufferCount; ++i) {
            if (buffers[i].start != MAP_FAILED && buffers[i].start != nullptr) {
                munmap(buffers[i].start, buffers[i].length);
            }
        }
        delete[] buffers;
        buffers = nullptr;
        bufferCount = 0;
    }

    // 디바이스 닫기
    if (fd >= 0) {
        close(fd);
        fd = -1;
    }
}

// ============================================================================
// Private 메서드 - 포맷 변환 및 유틸리티
// ============================================================================

void UVCCapture::convertYUYVtoUYVY(const uint8_t* yuyv_in, uint8_t* uyvy_out, size_t size) {
    // YUYV: | Y0 | U0 | Y1 | V0 |  (인덱스: 0, 1, 2, 3)
    // UYVY: | U0 | Y0 | V0 | Y1 |  (인덱스: 0, 1, 2, 3)

    for (size_t i = 0; i < size; i += 4) {
        uyvy_out[i + 0] = yuyv_in[i + 1];  // U0
        uyvy_out[i + 1] = yuyv_in[i + 0];  // Y0
        uyvy_out[i + 2] = yuyv_in[i + 3];  // V0
        uyvy_out[i + 3] = yuyv_in[i + 2];  // Y1
    }
}

int UVCCapture::xioctl(int request, void* arg) {
    int r;
    do {
        r = ioctl(fd, request, arg);
    } while (-1 == r && EINTR == errno);
    return r;
}