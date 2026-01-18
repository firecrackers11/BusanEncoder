// src/main.cpp

#include "EncodeWorker.h"
#include "EncoderUdpClient.h"
#include <iostream>
#include <string>
#include <mutex>
#include <condition_variable>
#include <atomic>
#include <csignal>
#include "spdlog/spdlog.h"
#include "spdlog/sinks/rotating_file_sink.h"

// 전역 동기화 객체 (프로그램 종료 대기용)
std::mutex g_mutex;
std::condition_variable g_cv;
bool g_shutdown_requested = false;

// OS 시그널 핸들러 (서비스 종료 요청 감지)
void signal_handler(int signal) {
    if (signal == SIGINT || signal == SIGTERM) {
        spdlog::info("Signal received ({}). Requesting service stop...", signal);
        {
            std::lock_guard<std::mutex> lock(g_mutex);
            g_shutdown_requested = true;
        }
        g_cv.notify_one();
    }
}

void SetupServiceLogging() {
    try {
        // 로그 파일 설정: /mnt/recording_data/service.log
        auto file_sink = std::make_shared<spdlog::sinks::rotating_file_sink_mt>(
            "/mnt/recording_data/service.log", 1024 * 1024 * 10, 5
        );

        auto logger = std::make_shared<spdlog::logger>("service_logger", file_sink);
        logger->set_level(spdlog::level::info);
        logger->set_pattern("[%Y-%m-%d %H:%M:%S.%e] [%l] %v");
        logger->flush_on(spdlog::level::err);
        spdlog::flush_every(std::chrono::seconds(3));
        spdlog::set_default_logger(logger);

    } catch (const spdlog::spdlog_ex &ex) {
        // 로그 초기화 실패 무시
    }
}

int main() {
    // 1. 시그널 핸들러 등록
    std::signal(SIGINT, signal_handler);
    std::signal(SIGTERM, signal_handler);

    SetupServiceLogging();

    // 2. 인코더 워커 초기화
    EncodeWorker worker;
    if (!worker.initialize()) {
        spdlog::error("EncodeWorker Initialization failed");
        return 1;
    }
    worker.start();

    // 3. UDP 클라이언트 시작
    spdlog::info("Initializing UDP Client...");
    EncoderUdpClient udpClient(worker, worker.getCameraName());

    spdlog::info("Starting UDP Client...");
    udpClient.Start();

    // 4. 메인 스레드 대기
    // 평소엔 여기서 계속 대기하다가, 서비스 종료 명령(systemctl stop)이 오면 풀림
    {
        std::unique_lock<std::mutex> lock(g_mutex);
        g_cv.wait(lock, []{ return g_shutdown_requested; });
    }

    // 5. 종료 처리
    spdlog::info("Stopping services...");

    udpClient.Stop(); // UDP 수신 종료
    worker.stop();    // 녹화/인코딩 종료

    spdlog::info("Service stopped gracefully.");
    return 0;
}