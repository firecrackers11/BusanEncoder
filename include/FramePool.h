//
// Created by bsoh on 25. 12. 5..
//

#ifndef ENCODEWORKER_FRAMEPOOL_H
#define ENCODEWORKER_FRAMEPOOL_H

#include "Frame.h"
#include <queue>
#include <mutex>
#include <condition_variable>

/**
 * @brief Frame 메모리를 재사용하기 위한 풀
 *
 * 매 프레임마다 new/delete를 하는 대신, 미리 할당된 Frame들을 재사용합니다.
 * 이를 통해 메모리 할당 오버헤드와 단편화를 줄입니다.
 */
class FramePool {
public:
    /**
     * @param poolSize 풀에 생성할 Frame 개수
     * @param frameWidth 프레임 너비
     * @param frameHeight 프레임 높이
     * @param bytesPerFrame 프레임당 바이트 수 (예: UYVY는 width * height * 2)
     */
    FramePool(size_t poolSize, int frameWidth, int frameHeight, size_t bytesPerFrame);
    ~FramePool();

    /**
     * @brief 풀에서 사용 가능한 Frame을 가져옵니다
     * @param timeout_ms 타임아웃 (밀리초), 0이면 즉시 반환
     * @return 사용 가능한 Frame 포인터, 없으면 nullptr
     */
    Frame* acquire(int timeout_ms = 0);

    /**
     * @brief Frame을 풀로 반환합니다
     * @param frame 반환할 Frame (nullptr이면 무시)
     */
    void release(Frame* frame);

    /**
     * @brief 대기 중인 모든 스레드를 깨웁니다 (종료 시 사용)
     */
    void shutdown();

    // 복사 방지
    FramePool(const FramePool&) = delete;
    FramePool& operator=(const FramePool&) = delete;

private:
    std::queue<Frame*> availableFrames;
    std::mutex mutex;
    std::condition_variable cv;
    bool isShutdown;

    // 풀에 있는 모든 Frame들 (소멸자에서 해제용)
    std::vector<Frame*> allFrames;
};



#endif //ENCODEWORKER_FRAMEPOOL_H