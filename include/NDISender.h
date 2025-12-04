#ifndef NDI_SENDER_H
#define NDI_SENDER_H

#include <string>
#include <cstdint>
#include <Processing.NDI.Lib.h>

/**
 * @brief NDI 비디오 송신 클래스
 *
 * UYVY 포맷의 비디오 프레임을 NDI 네트워크로 전송합니다.
 */
class NDISender {
public:
    /**
     * @brief 생성자
     */
    NDISender();

    /**
     * @brief 소멸자 - 자동으로 shutdown() 호출
     */
    ~NDISender();

    /**
     * @brief NDI sender 초기화
     *
     * @param sourceName NDI 소스 이름 (네트워크에서 보이는 이름)
     * @param width 비디오 너비
     * @param height 비디오 높이
     * @param framerate 프레임레이트 (기본값: 50fps)
     * @param groups NDI 그룹 (기본값: nullptr, 모든 그룹)
     * @return 성공 시 true, 실패 시 false
     */
    bool initialize(const std::string& sourceName,
                   int width,
                   int height,
                   double framerate = 50,
                   const char* groups = nullptr);

    /**
     * @brief UYVY 프레임 전송
     *
     * @param data UYVY 포맷 프레임 데이터
     * @param dataSize 데이터 크기 (바이트)
     * @param timestamp 타임스탬프 (마이크로초, 0이면 자동)
     * @return 성공 시 true, 실패 시 false
     */
    bool sendFrame(const uint8_t* data,
                  size_t dataSize,
                  uint64_t timestamp = 0);

    /**
     * @brief NDI sender 종료
     */
    void shutdown();

    /**
     * @brief 초기화 상태 확인
     */
    bool isReady() const { return isInitialized; }

    /**
     * @brief 현재 연결된 수신기 수
     */
    int getConnectionCount() const;

    /**
     * @brief 설정 정보 조회
     */
    int getWidth() const { return width; }
    int getHeight() const { return height; }
    int getFramerate() const { return framerate; }
    const std::string& getSourceName() const { return sourceName; }

    /**
     * @brief 전송 통계 조회
     */
    uint64_t getTotalFramesSent() const { return totalFramesSent; }

private:
    // NDI 인스턴스
    NDIlib_send_instance_t ndiSendInstance;

    // 상태
    bool isInitialized;

    // 비디오 설정
    int width;
    int height;
    double framerate;
    std::string sourceName;

    // NDI 비디오 프레임 구조체 (재사용)
    NDIlib_video_frame_v2_t videoFrame;

    // 통계
    uint64_t totalFramesSent;
};

#endif // NDI_SENDER_H