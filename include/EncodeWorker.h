#ifndef ENCODE_WORKER_H
#define ENCODE_WORKER_H

#include "Frame.h"
#include "FrameBuffer.h"
#include "FramePool.h"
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
    // 컴포넌트들
    UVCCapture capture;
    SubtitleRenderer subtitle;
    H264Encoder encoder;
    NDISender ndiSender;

    // 상태 플래그
    std::atomic<bool> running;
    std::atomic<bool> gameStarted;
    std::atomic<bool> recording;
    std::atomic<int> frameCounter;

    // Frame 메모리 풀 (핵심 개선 사항!)
    FramePool* framePool;

    // 버퍼들
    FrameBuffer captureBuffer;
    NDIFrameBuffer ndiBuffer;
    EncodingFrameBuffer encodeBuffer;

    // 스레드들
    std::thread captureThread;
    std::thread processThread;
    std::thread encodeThread;
    std::thread ndiThread;
    std::thread commandThread;

    // 커맨드 큐
    std::queue<Command> commandQueue;
    std::mutex commandMutex;
    std::condition_variable commandCV;

    // 타이밍
    std::chrono::steady_clock::time_point startTime;
    std::chrono::steady_clock::time_point currentFrameTime;

    // 파일 관련
    std::ofstream positionLogFile;
    std::string finalRecordingPath;
    std::string recordingRoot;
    std::string cameraName;

    // 설정
    double frame_rate;

    // 워커 루프들
    void captureLoop();
    void processLoop();
    void encodeLoop();
    void ndiLoop();
    void commandLoop();

    void handleCommand(const Command& cmd);
};

#endif // ENCODE_WORKER_H