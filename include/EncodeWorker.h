#ifndef ENCODE_WORKER_H
#define ENCODE_WORKER_H

#include "Frame.h"
#include "FrameBuffer.h"
#include "UVCCapture.h"
#include "SubtitleRenderer.h"
#include "H264Encoder.h"
#include "NDISender.h"

#include <thread>
#include <atomic>
#include <queue>
#include <mutex>
#include <condition_variable>
#include <fstream>

class EncodeWorker {
public:
    EncodeWorker();
    ~EncodeWorker();
    
    bool initialize();
    void start();
    void stop();
    void pushCommand(Command cmd);
    std::string getCameraName();
private:
    UVCCapture capture;
    SubtitleRenderer subtitle;
    H264Encoder encoder;
    NDISender ndiSender;

    std::atomic<bool> running;
    std::atomic<bool> gameStarted;
    std::atomic<bool> recording;
    std::atomic<int> frameCounter;

    FrameBuffer captureBuffer;
    NDIFrameBuffer ndiBuffer;
    EncodingFrameBuffer encodeBuffer;
    
    std::thread captureThread;
    std::thread processThread;
    std::thread encodeThread;
    std::thread ndiThread;
    std::thread commandThread;
    
    std::queue<Command> commandQueue;
    std::mutex commandMutex;
    std::condition_variable commandCV;

    std::chrono::steady_clock::time_point startTime;

    // 현재 프레임의 타임스탬프 (자막 동기화용)
    std::chrono::steady_clock::time_point currentFrameTime;
    std::ofstream positionLogFile;
    std::string finalRecordingPath; // 최종 저장될 파일명 저장
    std::string recordingRoot;
    std::string cameraName;

    double frame_rate;
    void captureLoop();
    void processLoop();
    void encodeLoop();
    void ndiLoop();
    void commandLoop();
    
    void handleCommand(const Command& cmd);
};

#endif // ENCODE_WORKER_H
