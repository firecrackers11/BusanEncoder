#include "FramePool.h"
#include <iostream>

FramePool::FramePool(size_t poolSize, int frameWidth, int frameHeight, size_t bytesPerFrame)
    : isShutdown(false) {
    
    std::cout << "[FramePool] Creating pool with " << poolSize << " frames" << std::endl;
    std::cout << "[FramePool] Frame size: " << frameWidth << "x" << frameHeight 
              << " (" << bytesPerFrame << " bytes)" << std::endl;
    
    // 미리 poolSize 개수만큼의 Frame을 생성
    for (size_t i = 0; i < poolSize; ++i) {
        Frame* frame = new Frame();
        frame->width = frameWidth;
        frame->height = frameHeight;
        frame->dataSize = bytesPerFrame;
        frame->data = new uint8_t[bytesPerFrame];
        
        allFrames.push_back(frame);
        availableFrames.push(frame);
    }
    
    std::cout << "[FramePool] Pool initialized" << std::endl;
}

FramePool::~FramePool() {
    std::lock_guard<std::mutex> lock(mutex);
    
    // 모든 Frame과 데이터 메모리 해제
    for (Frame* frame : allFrames) {
        if (frame) {
            if (frame->data) {
                delete[] frame->data;
            }
            delete frame;
        }
    }
    
    allFrames.clear();
    
    // 큐 비우기 (이미 해제된 포인터들이므로 실제 삭제는 안 함)
    while (!availableFrames.empty()) {
        availableFrames.pop();
    }
    
    std::cout << "[FramePool] Pool destroyed" << std::endl;
}

Frame* FramePool::acquire(int timeout_ms) {
    std::unique_lock<std::mutex> lock(mutex);
    
    if (timeout_ms == 0) {
        // 즉시 반환 (타임아웃 없음)
        if (availableFrames.empty()) {
            return nullptr;
        }
        Frame* frame = availableFrames.front();
        availableFrames.pop();
        return frame;
    } else {
        // 타임아웃이 있는 대기
        auto timeout = std::chrono::milliseconds(timeout_ms);
        if (!cv.wait_for(lock, timeout, [this] { 
            return !availableFrames.empty() || isShutdown; 
        })) {
            // 타임아웃
            return nullptr;
        }
        
        if (isShutdown || availableFrames.empty()) {
            return nullptr;
        }
        
        Frame* frame = availableFrames.front();
        availableFrames.pop();
        return frame;
    }
}

void FramePool::release(Frame* frame) {
    if (!frame) return;
    
    std::lock_guard<std::mutex> lock(mutex);
    
    // Frame을 풀로 반환
    availableFrames.push(frame);
    
    // 대기 중인 스레드 하나를 깨움
    cv.notify_one();
}

void FramePool::shutdown() {
    {
        std::lock_guard<std::mutex> lock(mutex);
        isShutdown = true;
    }
    cv.notify_all();
}