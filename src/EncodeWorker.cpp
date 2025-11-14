#include "EncodeWorker.h"
#include <iostream>
#include <chrono>

EncodeWorker::EncodeWorker() 
    : running(false), gameStarted(false), recording(false), frameCounter(0),
      captureBuffer(30, running), ndiBuffer(30, running), encodeBuffer(30, running) {
}

EncodeWorker::~EncodeWorker() {
    stop();
}

bool EncodeWorker::initialize() {
    if (!capture.initialize("/dev/video0")) {
        std::cerr << "Failed to initialize UVC capture" << std::endl;
        return false;
    }
    
    if (!subtitle.initialize()) {
        std::cerr << "Failed to initialize subtitle renderer" << std::endl;
        return false;
    }
    
    if (!ndiSender.initialize("GameStream", 1920, 1080)) {
        std::cerr << "Failed to initialize NDI sender" << std::endl;
        return false;
    }
    
    std::cout << "EncodeWorker initialized" << std::endl;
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
        
        if (gameStarted) {
            int currentFrame = frameCounter++;
            subtitle.renderSubtitle(frame, currentFrame, frame->timestamp);
        }
        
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
        case Command::START_GAME:
            gameStarted = true;
            frameCounter = 0;
            std::cout << "Game started" << std::endl;
            break;
            
        case Command::STOP_GAME:
            gameStarted = false;
            std::cout << "Game stopped" << std::endl;
            break;
            
        case Command::START_RECORDING:
            encoder.initialize(1920, 1080, 30, "output.mp4");
            recording = true;
            std::cout << "Recording started" << std::endl;
            break;
            
        case Command::STOP_RECORDING:
            recording = false;
            encoder.close();
            std::cout << "Recording stopped" << std::endl;
            break;
            
        case Command::SHUTDOWN:
            running = false;
            std::cout << "Shutdown command received" << std::endl;
            break;
    }
}
