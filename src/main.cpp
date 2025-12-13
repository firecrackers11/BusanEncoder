// src/main.cpp

#include "EncodeWorker.h"
#include "EncoderGrpcClient.h"
#include <iostream>
#include <string>
#include <grpcpp/grpcpp.h>
#include <mutex>
#include <condition_variable>
#include <atomic>
#include <cstdlib> // system() 함수 사용을 위해 필요
#include "spdlog/spdlog.h"
#include "spdlog/sinks/rotating_file_sink.h" // 파일 용량 제한 및 순환 저장

// 전역 또는 메인 범위의 동기화 객체
std::mutex g_mutex;
std::condition_variable g_cv;
bool g_shutdown_requested = false;
bool g_power_off_requested = false; // PC 종료 여부 플래그

void SetupServiceLogging() {
    try {
        // 1. 파일 싱크 생성 (Rotating)
        // 경로: /mnt/recording_data/service.log (절대 경로 필수)
        // 최대 크기: 10MB (10 * 1024 * 1024)
        // 백업 파일 개수: 5개 (service.log, service.1.log ... service.5.log)
        auto file_sink = std::make_shared<spdlog::sinks::rotating_file_sink_mt>(
            "/mnt/recording_data/service.log", 1024 * 1024 * 10, 5
        );

        // 2. 로거 생성 (콘솔 싱크 없이 파일 싱크만 주입)
        auto logger = std::make_shared<spdlog::logger>("service_logger", file_sink);

        // 3. 로그 레벨 및 패턴 설정
        logger->set_level(spdlog::level::info); // Info 이상만 기록
        logger->set_pattern("[%Y-%m-%d %H:%M:%S.%e] [%l] %v"); // [날짜 시간] [레벨] 메시지

        // 4. 중요: 에러 발생 시 즉시 파일에 쓰기 (Flush)
        // 서비스가 비정상 종료되더라도 에러 로그는 파일에 남아야 함
        logger->flush_on(spdlog::level::err);

        // 5. 주기적 Flush (선택 사항: 3초마다 디스크 기록)
        spdlog::flush_every(std::chrono::seconds(3));

        // 6. 전역 로거로 등록
        spdlog::set_default_logger(logger);

    } catch (const spdlog::spdlog_ex &ex) {
        // 로그 초기화 실패 시엔 어쩔 수 없이 stderr나 다른 방법 강구
        // 서비스라면 그냥 종료하거나 syslog 등을 고려
    }
}

int main() {
    SetupServiceLogging();

    // 1. 인코더 워커 초기화
    EncodeWorker worker;
    if (!worker.initialize()) {
        spdlog::error("EncodeWorker Initialization failed");
        return 1;
    }
    worker.start();

    // 2. gRPC 클라이언트 설정
    std::string target_address = "192.168.0.121:50051"; // 실제 재생기 IP로 변경 필요

    grpc::ChannelArguments args;

    // 1. 10초마다 Ping을 보냄 (연결 확인)
    args.SetInt(GRPC_ARG_KEEPALIVE_TIME_MS, 10000);

    // 2. Ping을 보낸 후 5초 안에 응답이 없으면 연결 끊김으로 간주
    args.SetInt(GRPC_ARG_KEEPALIVE_TIMEOUT_MS, 5000);

    // 3. 데이터 전송이 없어도 Ping을 보낼 수 있도록 허용 (중요!)
    // 1로 설정하면 "데이터가 오고 갈 때만" Ping을 보냄 -> 0으로 해야 유휴 상태에서도 감지 가능
    args.SetInt(GRPC_ARG_HTTP2_MAX_PINGS_WITHOUT_DATA, 0);

    // 4. 서버로부터 GOAWAY를 받아도 즉시 재시도하도록 설정 (선택 사항)
    args.SetInt(GRPC_ARG_HTTP2_MIN_RECV_PING_INTERVAL_WITHOUT_DATA_MS, 5000);

    EncoderGrpcClient grpcClient(
        grpc::CreateCustomChannel(target_address, grpc::InsecureChannelCredentials(), args), // CreateChannel -> CreateCustomChannel로 변경
        worker,
        worker.getCameraName()
    );

    // 콜백 함수 설정 (람다)
    grpcClient.SetShutdownHandler([&](bool power_off) {
        {
            std::lock_guard<std::mutex> lock(g_mutex);
            g_shutdown_requested = true;
            g_power_off_requested = power_off;
        }
        g_cv.notify_one(); // 메인 스레드 깨우기
    });

    spdlog::error("Starting gRPC Client...");
    grpcClient.Start();

    // 3. 메인 스레드 대기 (std::cin 대신 Condition Variable 사용)
    // 데몬 실행 시 여기서 블로킹되어 프로그램이 유지됨
    {
        std::unique_lock<std::mutex> lock(g_mutex);
        g_cv.wait(lock, []{ return g_shutdown_requested; });
    }

    // 4. 종료 처리
    spdlog::error("Stopping services...");
    grpcClient.Stop();
    worker.stop();     // 녹화 파일 정상 저장 등을 위해 반드시 호출

    // 5. PC 전원 종료 처리 (POWER_OFF 명령일 경우)
    if (g_power_off_requested) {
        spdlog::error("System shutting down...");
        // 리눅스 시스템 종료 명령 실행 (sudo 권한 필요)
        int ret = std::system("sudo poweroff");
        if (ret != 0) {
            spdlog::error("Failed to execute poweroff command.");
        }
    }

    return 0;
}