#ifndef FRAME_BUFFER_H
#define FRAME_BUFFER_H

#include "Frame.h"
#include <queue>
#include <mutex>
#include <condition_variable>
#include <atomic>

class FrameBuffer {
    std::queue<Frame*> buffer;
    std::mutex mtx;
    std::condition_variable cv;
    size_t maxSize;
    std::atomic<bool>& running;
    
public:
    FrameBuffer(size_t max, std::atomic<bool>& run);
    
    void push(Frame* frame);
    Frame* pop();
    bool tryPop(Frame*& frame);
    void wakeAll();
};

class EncodingFrameBuffer {
    std::queue<EncodingFrame> buffer;
    std::mutex mtx;
    std::condition_variable cv;
    size_t maxSize;
    std::atomic<bool>& running;
    
public:
    EncodingFrameBuffer(size_t max, std::atomic<bool>& run);
    ~EncodingFrameBuffer();
    
    void push(const uint8_t* data, size_t size);
    bool tryPop(EncodingFrame& frame);
    void wakeAll();
};

class NDIFrameBuffer {
    std::queue<NDIFrame> buffer;
    mutable std::mutex mtx;
    std::condition_variable cv;
    size_t maxSize;
    std::atomic<bool>& running;
    
public:
    NDIFrameBuffer(size_t max, std::atomic<bool>& run);
    ~NDIFrameBuffer();

    bool tryPush(const uint8_t* data, size_t size, int width, int height);
    void push(const uint8_t* data, size_t size, int width, int height);
    NDIFrame* pop();
    void wakeAll();
    size_t size() const {
        std::lock_guard<std::mutex> lock(mtx);
        return buffer.size();
    }
};

#endif // FRAME_BUFFER_H
