#include "EncodeWorker.h"
#include "ConfigLoader.h"
#include <iostream>
#include <chrono>
#include <filesystem>
#include "spdlog/spdlog.h"
#include "spdlog/sinks/rotating_file_sink.h"

EncodeWorker::EncodeWorker()
    : running(false), gameStarted(false), recording(false), frameCounter(0),
      framePool(nullptr),
      captureBuffer(30, running), ndiBuffer(30, running), encodeBuffer(120, running) {
}

EncodeWorker::~EncodeWorker() {
    stop();

    // FramePool 정리
    if (framePool) {
        delete framePool;
        framePool = nullptr;
    }
}

std::string EncodeWorker::getCameraName() {
    return cameraName;
}

bool EncodeWorker::initialize() {
    char result[PATH_MAX];
    ssize_t count = readlink("/proc/self/exe", result, PATH_MAX);

    std::filesystem::path configPath;

    if (count != -1) {
        std::filesystem::path exePath(std::string(result, count));
        configPath = exePath.parent_path() / "config.toml";
    } else {
        configPath = "config.toml";
    }

    std::cout << "[Info] Loading config from: " << configPath.string() << std::endl;

    AppSettings settings = ConfigLoader::loadAppSettings(configPath.string());

    cameraName = settings.cameraAlias;
    recordingRoot = settings.recordingRoot;
    frame_rate = settings.frameRate;

    std::cout << "configs Frame Rate: " << frame_rate << std::endl;

    // ============================================================================
    // FramePool 초기화 (핵심 개선 사항!)
    // ============================================================================
    // UYVY 포맷: width * height * 2 bytes
    size_t frameSize = 1920 * 1080 * 2;

    // 15개의 Frame을 미리 할당
    // - 4개: V4L2 버퍼
    // - 30개: captureBuffer 최대 크기
    // - 여유분 고려하여 약간 더 할당
    // 실제로는 captureBuffer 크기 + 처리 중인 프레임 수 정도면 충분
    framePool = new FramePool(40, 1920, 1080, frameSize);

    std::cout << "[EncodeWorker] Frame pool created" << std::endl;

    // ============================================================================
    // UVCCapture 초기화 (FramePool 전달)
    // ============================================================================
    if (!capture.initialize("/dev/video0", 1920, 1080, frame_rate, framePool)) {
        std::cerr << "Failed to initialize UVC capture" << std::endl;
        return false;
    }

    if (!subtitle.initialize(settings)) {
        std::cerr << "Failed to initialize subtitle renderer" << std::endl;
        return false;
    }

    if (!ndiSender.initialize("GameStream", 1920, 1080, frame_rate)) {
        std::cerr << "Failed to initialize NDI sender" << std::endl;
        return false;
    }

    std::cout << "EncodeWorker initialized with frame rate: " << frame_rate << std::endl;
    return true;
}

void EncodeWorker::start() {
    running = true;

    captureThread = std::thread(&EncodeWorker::captureLoop, this);
    processThread = std::thread(&EncodeWorker::processLoop, this);
    encodeThread = std::thread(&EncodeWorker::encodeLoop, this);
    ndiThread = std::thread(&EncodeWorker::ndiLoop, this);
    commandThread = std::thread(&EncodeWorker::commandLoop, this);

    std::cout << "EncodeWorker started" << std::endl;
}

void EncodeWorker::stop() {
    if (!running) return;

    running = false;

    // 모든 대기 중인 스레드 깨우기
    captureBuffer.wakeAll();
    ndiBuffer.wakeAll();
    encodeBuffer.wakeAll();
    commandCV.notify_all();

    // FramePool도 종료
    if (framePool) {
        framePool->shutdown();
    }

    // 스레드 종료 대기
    if (captureThread.joinable()) captureThread.join();
    if (processThread.joinable()) processThread.join();
    if (encodeThread.joinable()) encodeThread.join();
    if (ndiThread.joinable()) ndiThread.join();
    if (commandThread.joinable()) commandThread.join();

    std::cout << "EncodeWorker stopped" << std::endl;
}

void EncodeWorker::pushCommand(Command cmd) {
    std::lock_guard<std::mutex> lock(commandMutex);
    commandQueue.push(cmd);
    commandCV.notify_one();
}

void EncodeWorker::captureLoop() {
    capture.start();

    while (running) {
        // 내부에서 select로 대기하므로, 여기서 바로 리턴되지 않고
        // 프레임이 올 때까지(약 16ms) 블로킹됩니다.
        Frame* frame = capture.captureFrame();

        if (frame) {
            captureBuffer.push(frame);
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        } else {
            // select 타임아웃이나 에러 등으로 nullptr가 온 경우
            // 여기서만 살짝 쉬어줍니다. (정상 작동 시 여기로 안 옴)
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    }

    std::cout << "Capture loop ended" << std::endl;
}

void EncodeWorker::processLoop() {
    while (running) {
        Frame* frame = captureBuffer.pop();
        if (!frame) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
            break;
        }

        // 타임 기반 프레임 인덱스 계산 (필요시)
        long timeBasedFrameIndex = 0;
        if (gameStarted) {
            auto now = std::chrono::steady_clock::now();
            auto elapsedMicro = std::chrono::duration_cast<std::chrono::microseconds>(now - startTime).count();
            timeBasedFrameIndex = elapsedMicro / 20000;  // 50fps 기준
        }

        // 자막 렌더링 (필요시 주석 해제)
        subtitle.renderSubtitle(frame, timeBasedFrameIndex, frame->timestamp);

        // 녹화 중이면 인코딩 버퍼에 추가
        if (recording) {
            encodeBuffer.push(frame->data, frame->dataSize);
            //subtitle.renderRecStatus(frame);
        }

        // [중요 변경] 2. NDI (2순위, 녹화 방해 금지)
        // 기존: ndiBuffer.push(...) -> NDI 밀리면 여기서 멈춰서 녹화도 못함.
        // 변경: tryPush(...) -> NDI 밀리면 그냥 건너뛰고 다음 프레임 처리하러 감.
        if (!ndiBuffer.tryPush(frame->data, frame->dataSize, frame->width, frame->height)) {
            // NDI 버퍼 꽉 참 (네트워크 지연 등)
            // 녹화를 위해 NDI 프레임을 희생합니다.
            // (필요하다면 로그 출력: "NDI Dropped to save Recording")
        }

        capture.releaseFrame(frame);
        //std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }

    std::cout << "Process loop ended" << std::endl;
}

void EncodeWorker::encodeLoop() {
    while (running) {
        EncodingFrame frame;
        if (encodeBuffer.tryPop(frame)) {
            // 1. 인코딩 성공 여부 확인
            bool success = encoder.encodeFrame(frame.data, frame.size);

            // 2. 실패 시 조치 (예: 로그 출력 및 녹화 상태 강제 종료)
            if (!success && recording) {
                spdlog::error("[Critical] FFmpeg writing failed! Stopping recording state internally.");

                // 방법 A: 단순히 녹화 플래그를 꺼서 더 이상 버퍼에 쌓지 않게 함
                recording = false;

                // 방법 B (권장): 메인 스레드나 gRPC에 알림을 보내 재시작 유도 (구조에 따라 복잡할 수 있음)
                // 지금은 최소한 무의미한 작업을 멈추도록 recording = false 처리
            }

            delete[] frame.data;
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        } else {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    }

    std::cout << "Encode loop ended" << std::endl;
}

void EncodeWorker::ndiLoop() {
    // [추가] Pre-roll (초기 버퍼링) 설정
    // 60fps 기준 10~15프레임(약 0.2초) 정도를 모아서 출발시킵니다.
    // 이렇게 하면 수신측이 이 데이터를 한 번에 받아 초기 버퍼를 확보하게 됩니다.
    const size_t PRE_BUFFER_THRESHOLD = 15;

    std::cout << "[NDI] Buffering... waiting for " << PRE_BUFFER_THRESHOLD << " frames." << std::endl;

    while (running) {
        // 버퍼가 찰 때까지 대기 (CPU 소모 방지 sleep)
        if (ndiBuffer.size() >= PRE_BUFFER_THRESHOLD) {
            std::cout << "[NDI] Buffer filled! Starting transmission." << std::endl;
            break;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }

    while (running) {
        NDIFrame* frame = ndiBuffer.pop();
        if (!frame) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
            break;
        };

        if (recording) {
            subtitle.renderRecStatus(frame->data);
        }

        ndiSender.sendFrame(frame->data, frame->size, 0);

        delete[] frame->data;  // NDIFrame의 데이터는 복사본이므로 삭제
        delete frame;
        //std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }

    std::cout << "NDI loop ended" << std::endl;
}

void EncodeWorker::commandLoop() {
    while (running) {
        std::unique_lock<std::mutex> lock(commandMutex);
        commandCV.wait(lock, [this] { return !commandQueue.empty() || !running; });

        if (!running) break;

        Command cmd = commandQueue.front();
        commandQueue.pop();
        lock.unlock();

        handleCommand(cmd);
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }

    std::cout << "Command loop ended" << std::endl;
}

void EncodeWorker::handleCommand(const Command& cmd) {
    switch (cmd.type) {
        case Command::RESET_GAME:
            gameStarted = false;
            subtitle.reset(cmd.text_data);
            spdlog::info("reset game " + cmd.text_data);
            break;

        case Command::START_GAME:
            gameStarted = true;
            frameCounter = 0;
            startTime = std::chrono::steady_clock::now();
            subtitle.startGame();
            spdlog::info("game started");
            break;

        case Command::STOP_GAME:
            gameStarted = false;
            spdlog::info("game stopped");
            break;

        case Command::START_RECORDING: {
            startTime = std::chrono::steady_clock::now();

            std::filesystem::path rootPath(recordingRoot);
            std::filesystem::path filePath(cameraName + "_" + cmd.recording_file_name);
            std::filesystem::path fullPath = rootPath / filePath;

            if (!fullPath.parent_path().empty()) {
                std::filesystem::create_directories(fullPath.parent_path());
            }

            finalRecordingPath = fullPath.string();
            std::string tempFilePath = finalRecordingPath + ".part";

            encoder.initialize(1920, 1080, frame_rate, tempFilePath);
            recording = true;

            try {
                std::filesystem::path logPathObj = fullPath;
                logPathObj.replace_extension(".txt");
                std::string logPath = logPathObj.string();

                positionLogFile.open(logPath, std::ios::out | std::ios::trunc);

                if (positionLogFile.is_open()) {
                    spdlog::info("Position log file opened: ");
                } else {
                    spdlog::error("Failed to open position log file!: ");
                }
            }
            catch (std::exception& e) {
                spdlog::error("Log file error: {}", e.what());
            }

            spdlog::error("Recording started (Temp: " + tempFilePath);
        }
            break;

        case Command::STOP_RECORDING:
            recording = false;
            gameStarted = false;
            encoder.close();

            if (!finalRecordingPath.empty()) {
                std::string tempFilePath = finalRecordingPath + ".part";

                if (std::rename(tempFilePath.c_str(), finalRecordingPath.c_str()) == 0) {
                    std::cout << "Recording saved successfully: " << finalRecordingPath << std::endl;
                } else {
                    std::perror("Failed to rename recording file");
                    std::cerr << "File remains at: " << tempFilePath << std::endl;
                }

                finalRecordingPath.clear();
            }

            if (positionLogFile.is_open()) {
                positionLogFile.close();
            }

            std::cout << "Recording stopped" << std::endl;
            break;

        case Command::UPDATE_CORNER:
            if (recording && positionLogFile.is_open()) {
                positionLogFile << cmd.text_data << std::endl;
                positionLogFile.flush();
            }
            break;

        case Command::UPDATE_LAP_TEXT:
            subtitle.updateLapText(cmd.text_data);
            break;

        case Command::UPDATE_LAST200M:
            subtitle.triggerLast200m(cmd.text_data);
            break;

        case Command::UPDATE_ROUND_INFO:
            subtitle.updateRoundInfo(cmd.text_data);
            break;

        case Command::SHUTDOWN:
            running = false;
            std::cout << "Shutdown command received" << std::endl;
            break;
    }
}