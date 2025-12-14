#include "NDISender.h"
#include <iostream>
#include <cstring>

// ============================================================================
// 생성자 및 소멸자
// ============================================================================

NDISender::NDISender()
    : ndiSendInstance(nullptr), isInitialized(false),
      width(0), height(0), framerate(50), totalFramesSent(0) {
    // videoFrame 구조체 초기화
    memset(&videoFrame, 0, sizeof(videoFrame));
}

NDISender::~NDISender() {
    shutdown();
}

// ============================================================================
// Public 메서드
// ============================================================================

bool NDISender::initialize(const std::string& sourceName,
                          int width,
                          int height,
                          double framerate,
                          const char* groups) {
    if (isInitialized) {
        std::cerr << "[NDISender] Already initialized" << std::endl;
        return false;
    }

    try {
        this->sourceName = sourceName;
        this->width = width;
        this->height = height;
        this->framerate = framerate;

        std::cout << "[NDISender] Initializing..." << std::endl;
        std::cout << "  Source name: " << sourceName << std::endl;
        std::cout << "  Resolution: " << width << "x" << height << std::endl;
        std::cout << "  Framerate: " << framerate << " fps" << std::endl;

        // 1. NDI 라이브러리 초기화
        if (!NDIlib_initialize()) {
            std::cerr << "[NDISender] Failed to initialize NDI library" << std::endl;
            std::cerr << "  Please check if NDI runtime is installed correctly" << std::endl;
            return false;
        }
        std::cout << "[NDISender] NDI library initialized" << std::endl;

        // 2. NDI sender 생성 설정
        NDIlib_send_create_t sendCreateSettings;
        memset(&sendCreateSettings, 0, sizeof(sendCreateSettings));

        sendCreateSettings.p_ndi_name = sourceName.c_str();
        sendCreateSettings.p_groups = groups;
        sendCreateSettings.clock_video = true;   // 비디오 클럭 사용
        sendCreateSettings.clock_audio = false;  // 오디오 사용 안 함

        // 3. NDI sender 인스턴스 생성
        ndiSendInstance = NDIlib_send_create(&sendCreateSettings);
        if (!ndiSendInstance) {
            std::cerr << "[NDISender] Failed to create NDI sender instance" << std::endl;
            NDIlib_destroy();
            return false;
        }
        std::cout << "[NDISender] Sender instance created" << std::endl;

        // 4. NDI 비디오 프레임 구조체 설정
        videoFrame.xres = width;
        videoFrame.yres = height;
        videoFrame.FourCC = NDIlib_FourCC_type_UYVY;  // UYVY 포맷

        if (std::abs(framerate - 59.94) < 0.01) {
            videoFrame.frame_rate_N = 60000;
            videoFrame.frame_rate_D = 1001;
        }
        else if (std::abs(framerate - 29.97) < 0.01) {
            videoFrame.frame_rate_N = 30000;
            videoFrame.frame_rate_D = 1001;
        }
        else if (std::abs(framerate - 23.976) < 0.01) {
            videoFrame.frame_rate_N = 24000;
            videoFrame.frame_rate_D = 1001;
        }
        else {
            // 정수 프레임레이트 (30, 50, 60 등) 처리
            // 예: 60.0 -> 60000 / 1000
            videoFrame.frame_rate_N = (int)(framerate * 1000.0);
            videoFrame.frame_rate_D = 1000;
        }

        videoFrame.picture_aspect_ratio = 16.0f/9.0f;///(float)width / (float)height;
        videoFrame.frame_format_type = NDIlib_frame_format_type_progressive;
        videoFrame.timecode = NDIlib_send_timecode_synthesize;  // 자동 타임코드
        videoFrame.line_stride_in_bytes = width * 2;  // UYVY는 픽셀당 2바이트
        videoFrame.p_data = nullptr;  // sendFrame()에서 설정
        videoFrame.p_metadata = nullptr;
        videoFrame.timestamp = 0;

        std::cout << "[NDISender] Video frame settings:" << std::endl;
        std::cout << "  Format: UYVY (Progressive)" << std::endl;
        std::cout << "  Aspect ratio: " << videoFrame.picture_aspect_ratio << std::endl;
        std::cout << "  Line stride: " << videoFrame.line_stride_in_bytes << " bytes" << std::endl;

        isInitialized = true;
        totalFramesSent = 0;

        std::cout << "[NDISender] Initialization complete" << std::endl;
        std::cout << "[NDISender] Waiting for connections..." << std::endl;

        return true;

    } catch (const std::exception& e) {
        std::cerr << "[NDISender] Initialization failed: " << e.what() << std::endl;
        shutdown();
        return false;
    }
}

bool NDISender::sendFrame(const uint8_t* data,
                         size_t dataSize,
                         uint64_t timestamp) {
    if (!isInitialized) {
        std::cerr << "[NDISender] Not initialized" << std::endl;
        return false;
    }

    if (!data) {
        std::cerr << "[NDISender] Invalid data pointer" << std::endl;
        return false;
    }

    // 예상 데이터 크기 확인
    size_t expectedSize = width * height * 2;  // UYVY는 픽셀당 2바이트
    if (dataSize != expectedSize) {
        std::cerr << "[NDISender] Invalid data size: " << dataSize
                  << " (expected: " << expectedSize << ")" << std::endl;
        return false;
    }

    try {
        // 프레임 데이터 설정
        videoFrame.p_data = (uint8_t*)data;

        // 타임스탬프 설정 (0이면 자동 생성)
        if (timestamp != 0) {
            videoFrame.timestamp = timestamp;
            videoFrame.timecode = timestamp;
        }

        // NDI로 프레임 전송
        NDIlib_send_send_video_v2(ndiSendInstance, &videoFrame);

        totalFramesSent++;

        // 디버그 출력 (매 100 프레임마다)
        //if (totalFramesSent % 100 == 0) {
        //    int connections = getConnectionCount();
            //std::cout << "[NDISender] Frame " << totalFramesSent
            //          << " sent (connections: " << connections << ")" << std::endl;
        //}

        return true;

    } catch (const std::exception& e) {
        std::cerr << "[NDISender] Failed to send frame: " << e.what() << std::endl;
        return false;
    }
}

void NDISender::shutdown() {
    if (!isInitialized) return;

    std::cout << "[NDISender] Shutting down..." << std::endl;

    // NDI sender 인스턴스 해제
    if (ndiSendInstance) {
        NDIlib_send_destroy(ndiSendInstance);
        ndiSendInstance = nullptr;
        std::cout << "[NDISender] Sender instance destroyed" << std::endl;
    }

    // NDI 라이브러리 정리
    NDIlib_destroy();
    std::cout << "[NDISender] NDI library destroyed" << std::endl;

    isInitialized = false;

    // 최종 통계
    std::cout << "[NDISender] Total frames sent: " << totalFramesSent << std::endl;
    std::cout << "[NDISender] Shutdown complete" << std::endl;
}

int NDISender::getConnectionCount() const {
    if (!isInitialized || !ndiSendInstance) {
        return 0;
    }

    // 현재 연결된 수신기 수 조회
    // timeout=0: 즉시 반환
    return NDIlib_send_get_no_connections(ndiSendInstance, 0);
}