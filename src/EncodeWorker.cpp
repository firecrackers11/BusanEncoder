#include "EncodeWorker.h"
#include "ConfigLoader.h"
#include <iostream>
#include <chrono>
#include <filesystem>
#include "spdlog/spdlog.h"
#include "spdlog/sinks/rotating_file_sink.h" // 파일 용량 제한 및 순환 저장

EncodeWorker::EncodeWorker() 
    : running(false), gameStarted(false), recording(false), frameCounter(0),
      captureBuffer(30, running), ndiBuffer(30, running), encodeBuffer(30, running) {
}

EncodeWorker::~EncodeWorker() {
    stop();
}

std::string EncodeWorker::getCameraName() {
    return cameraName;
}

bool EncodeWorker::initialize() {
    char result[PATH_MAX];
    ssize_t count = readlink("/proc/self/exe", result, PATH_MAX);

    std::filesystem::path configPath;

    if (count != -1) {
        // 실행 파일의 전체 경로 (예: /home/user/project/build/app)
        std::filesystem::path exePath(std::string(result, count));

        // 실행 파일이 있는 디렉토리 + config.toml (예: /home/user/project/build/config.toml)
        configPath = exePath.parent_path() / "config.toml";
    } else {
        // 실패 시 혹시 모르니 기본값 사용
        configPath = "config.toml";
    }

    std::cout << "[Info] Loading config from: " << configPath.string() << std::endl;

    // 계산된 절대 경로를 넘겨줍니다.
    AppSettings settings = ConfigLoader::loadAppSettings(configPath.string());

    cameraName = settings.cameraAlias;
    recordingRoot = settings.recordingRoot;
    frame_rate = settings.frameRate;

    std::cout << "configs Frame Rate: " << frame_rate << std::endl;

    if (!capture.initialize("/dev/video0", 1920, 1080, frame_rate)) {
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
    
    std::cout << "EncodeWorker initialized dfff" << frame_rate << std::endl;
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
    
    captureBuffer.wakeAll();
    ndiBuffer.wakeAll();
    encodeBuffer.wakeAll();
    commandCV.notify_all();
    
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
        Frame* frame = capture.captureFrame();
        if (frame) {
            captureBuffer.push(frame);
        }
    }
    
    std::cout << "Capture loop ended" << std::endl;
}

void EncodeWorker::processLoop() {
    while (running) {
        Frame* frame = captureBuffer.pop();
        if (!frame) break;

        if (processing)
        long timeBasedFrameIndex = 0; // 50fps 기준 프레임 인덱스 (0, 1, 2...)
        if (recording && gameStarted) {
            // 1. 현재 시점과 시작 시점의 차이 계산 (마이크로초)
            auto now = std::chrono::steady_clock::now();
            auto elapsedMicro = std::chrono::duration_cast<std::chrono::microseconds>(now - startTime).count();

            // 2. 50fps 기준(20ms = 20000us)으로 몇 번째 프레임인지 계산 (내림 처리)
            // 예: 16ms 경과 -> 0번, 22ms 경과 -> 1번, 35ms 경과 -> 1번, 41ms 경과 -> 2번
            timeBasedFrameIndex = elapsedMicro / 20000;
        }

        // 3. 자막 렌더러에 "50fps 기준 인덱스" 전달
        // timestamp는 실제 프레임 캡처 시간 전달 (싱크 맞추기 위함)
        //subtitle.renderSubtitle(frame, timeBasedFrameIndex, frame->timestamp);
        
        ndiBuffer.push(frame->data, frame->dataSize, frame->width, frame->height);
        
        if (recording) {
            encodeBuffer.push(frame->data, frame->dataSize);
        }
        
        capture.releaseFrame(frame);
    }
    
    std::cout << "Process loop ended" << std::endl;
}

void EncodeWorker::encodeLoop() {
    while (running) {
        EncodingFrame frame;
        if (encodeBuffer.tryPop(frame)) {
            encoder.encodeFrame(frame.data, frame.size);
            delete[] frame.data;
        } else {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    }
    
    std::cout << "Encode loop ended" << std::endl;
}

void EncodeWorker::ndiLoop() {
    while (running) {
        NDIFrame* frame = ndiBuffer.pop();
        if (!frame) break;
        
        ndiSender.sendFrame(frame->data, frame->size, 0);
        
        delete[] frame->data;
        delete frame;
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
    }
    
    std::cout << "Command loop ended" << std::endl;
}

void EncodeWorker::handleCommand(const Command& cmd) {
    switch (cmd.type) {
        case Command::RESET_GAME:
            gameStarted = false;
            subtitle.reset(cmd.text_data);
            break;

        case Command::START_GAME:
            gameStarted = true;
            frameCounter = 0;
            startTime = std::chrono::steady_clock::now();
            std::cout << "Game started" << std::endl;
            break;
            
        case Command::STOP_GAME:
            gameStarted = false;

            std::cout << "Game stopped" << std::endl;
            break;
            
        case Command::START_RECORDING: {
            startTime = std::chrono::steady_clock::now();

            // 1. 경로 결합 (std::filesystem 활용)
            std::filesystem::path rootPath(recordingRoot);


            std::filesystem::path filePath(cameraName + "_" + cmd.recording_file_name);

            // 전체 경로 객체 생성 (예: /mnt/recording/video.mp4)
            std::filesystem::path fullPath = rootPath / filePath;

            // 부모 디렉토리가 존재하는지 확인하고 없으면 생성 (안전장치)
            // 이 코드가 없으면 폴더가 없을 때 파일 생성이 실패합니다.
            if (!fullPath.parent_path().empty()) {
                std::filesystem::create_directories(fullPath.parent_path());
            }

            finalRecordingPath = fullPath.string();

            // 2. 임시 파일명 (.part)
            // 인코더에는 string으로 전달
            std::string tempFilePath = finalRecordingPath + ".part";

            encoder.initialize(1920, 1080, frame_rate, tempFilePath);
            recording = true;

            try {
                // 3. 로그 파일 경로 생성 (filesystem 활용)
                // fullPath를 복사한 뒤 확장자만 .txt로 교체
                std::filesystem::path logPathObj = fullPath;
                logPathObj.replace_extension(".txt");

                // string으로 변환하여 open
                std::string logPath = logPathObj.string();

                positionLogFile.open(logPath, std::ios::out | std::ios::app);

                if (positionLogFile.is_open()) {
                    std::cout << "Position log file opened: " << logPath << std::endl;
                } else {
                    std::cerr << "Failed to open position log file!: " << logPath << std::endl;
                }
            }
            catch (std::exception& e) {
                std::cerr << "Log file error: " << e.what() << std::endl;
            }

            std::cout << "Recording started (Temp: " << tempFilePath << ")" << std::endl;
        }
            break;

        case Command::STOP_RECORDING:
            recording = false;
            gameStarted = false;

            // 1. 인코더 닫기 (파일 기록 마무리)
            // 주의: encoder.close()는 내부적으로 ffmpeg 파이프를 닫거나
            // av_write_trailer()를 호출하여 파일 쓰기가 완전히 끝날 때까지 블로킹되어야 합니다.
            encoder.close();

            // 2. 파일 이름 변경 (임시 -> 최종)
            if (!finalRecordingPath.empty()) {
                std::string tempFilePath = finalRecordingPath + ".part";

                // std::rename(old_name, new_name)
                // 리눅스 파일 시스템(우분투)에서 rename은 atomic 연산에 가깝습니다.
                if (std::rename(tempFilePath.c_str(), finalRecordingPath.c_str()) == 0) {
                    std::cout << "Recording saved successfully: " << finalRecordingPath << std::endl;
                } else {
                    // 실패 시 에러 출력 (권한 문제, 경로 문제 등)
                    std::perror("Failed to rename recording file");
                    std::cerr << "File remains at: " << tempFilePath << std::endl;
                }

                // 변수 초기화
                finalRecordingPath.clear();
            }

            std::cout << "Recording stopped" << std::endl;
            break;

        case Command::UPDATE_CORNER:
            if (recording && positionLogFile.is_open()) {
                // 파일에 기록하고 즉시 저장 (flush)
                // 필요하다면 포맷팅을 여기서 수행할 수도 있습니다.
                // 현재는 서버가 준 포맷 그대로 저장한다고 가정합니다.
                positionLogFile << cmd.text_data << std::endl;

                // *중요*: 시스템이 비정상 종료되더라도 데이터가 남도록 flush 수행
                positionLogFile.flush();

                // (선택 사항) 화면에도 코너 정보를 띄워야 한다면 자막 렌더러에도 전달
                // subtitle.updateCorner(cmd.text_data);
            }

            break;

        case Command::UPDATE_LAP_TEXT:
            subtitle.updateLapText(cmd.text_data);
            break;

        case Command::UPDATE_LAST200M:
            subtitle.triggerLast200m(cmd.text_data);
            break;

        case Command::SHUTDOWN:
            running = false;
            std::cout << "Shutdown command received" << std::endl;
            break;
    }
}
