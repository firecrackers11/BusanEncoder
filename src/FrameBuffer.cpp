#include "FrameBuffer.h"
#include <cstring>

// FrameBuffer 구현
FrameBuffer::FrameBuffer(size_t max, std::atomic<bool>& run) 
    : maxSize(max), running(run) {}

void FrameBuffer::push(Frame* frame) {
    std::unique_lock<std::mutex> lock(mtx);
    cv.wait(lock, [this] { return buffer.size() < maxSize || !running; });
    if (running) {
        buffer.push(frame);
    }
    cv.notify_one();
}

Frame* FrameBuffer::pop() {
    std::unique_lock<std::mutex> lock(mtx);
    cv.wait(lock, [this] { return !buffer.empty() || !running; });
    if (!running || buffer.empty()) return nullptr;
    Frame* frame = buffer.front();
    buffer.pop();
    cv.notify_one();
    return frame;
}

bool FrameBuffer::tryPop(Frame*& frame) {
    std::lock_guard<std::mutex> lock(mtx);
    if (buffer.empty()) return false;
    frame = buffer.front();
    buffer.pop();
    cv.notify_one();
    return true;
}

void FrameBuffer::wakeAll() {
    cv.notify_all();
}

// EncodingFrameBuffer 구현
EncodingFrameBuffer::EncodingFrameBuffer(size_t max, std::atomic<bool>& run) 
    : maxSize(max), running(run) {}

EncodingFrameBuffer::~EncodingFrameBuffer() {
    EncodingFrame frame;
    while (tryPop(frame)) {
        delete[] frame.data;
    }
}

void EncodingFrameBuffer::push(const uint8_t* data, size_t size) {
    uint8_t* copiedData = new uint8_t[size];
    std::memcpy(copiedData, data, size);
    
    std::unique_lock<std::mutex> lock(mtx);
    cv.wait(lock, [this] { return buffer.size() < maxSize || !running; });
    if (running) {
        buffer.push({copiedData, size});
    } else {
        delete[] copiedData;
    }
    cv.notify_one();
}

bool EncodingFrameBuffer::tryPop(EncodingFrame& frame) {
    std::lock_guard<std::mutex> lock(mtx);
    if (buffer.empty()) return false;
    frame = buffer.front();
    buffer.pop();
    cv.notify_one();
    return true;
}

void EncodingFrameBuffer::wakeAll() {
    cv.notify_all();
}

// NDIFrameBuffer 구현
NDIFrameBuffer::NDIFrameBuffer(size_t max, std::atomic<bool>& run) 
    : maxSize(max), running(run) {}

NDIFrameBuffer::~NDIFrameBuffer() {
    std::lock_guard<std::mutex> lock(mtx);
    while (!buffer.empty()) {
        delete[] buffer.front().data;
        buffer.pop();
    }
}

void NDIFrameBuffer::push(const uint8_t* data, size_t size, int width, int height) {
    uint8_t* copiedData = new uint8_t[size];
    std::memcpy(copiedData, data, size);
    
    std::unique_lock<std::mutex> lock(mtx);
    cv.wait(lock, [this] { return buffer.size() < maxSize || !running; });
    if (running) {
        buffer.push({copiedData, size, width, height});
    } else {
        delete[] copiedData;
    }
    cv.notify_one();
}

NDIFrame* NDIFrameBuffer::pop() {
    std::unique_lock<std::mutex> lock(mtx);
    cv.wait(lock, [this] { return !buffer.empty() || !running; });
    if (!running || buffer.empty()) return nullptr;
    NDIFrame* frame = new NDIFrame(buffer.front());
    buffer.pop();
    cv.notify_one();
    return frame;
}

void NDIFrameBuffer::wakeAll() {
    cv.notify_all();
}
