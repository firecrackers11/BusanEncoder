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

// 전역 또는 메인 범위의 동기화 객체
std::mutex g_mutex;
std::condition_variable g_cv;
bool g_shutdown_requested = false;
bool g_power_off_requested = false; // PC 종료 여부 플래그

int main() {
    // 1. 인코더 워커 초기화
    EncodeWorker worker;
    if (!worker.initialize()) {
        std::cerr << "EncodeWorker Initialization failed" << std::endl;
        return 1;
    }
    worker.start();

    // 2. gRPC 클라이언트 설정
    std::string target_address = "192.168.0.121:50051"; // 실제 재생기 IP로 변경 필요

    // GrpcClient에 '종료 콜백'을 전달하여, 원격 명령 수신 시 메인을 깨우도록 함
    EncoderGrpcClient grpcClient(
        grpc::CreateChannel(target_address, grpc::InsecureChannelCredentials()),
        worker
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

    std::cout << "Starting gRPC Client..." << std::endl;
    grpcClient.Start();

    // 3. 메인 스레드 대기 (std::cin 대신 Condition Variable 사용)
    // 데몬 실행 시 여기서 블로킹되어 프로그램이 유지됨
    {
        std::unique_lock<std::mutex> lock(g_mutex);
        g_cv.wait(lock, []{ return g_shutdown_requested; });
    }

    // 4. 종료 처리
    std::cout << "Stopping services..." << std::endl;
    grpcClient.Stop();
    worker.stop();     // 녹화 파일 정상 저장 등을 위해 반드시 호출

    // 5. PC 전원 종료 처리 (POWER_OFF 명령일 경우)
    if (g_power_off_requested) {
        std::cout << "System shutting down..." << std::endl;
        // 리눅스 시스템 종료 명령 실행 (sudo 권한 필요)
        int ret = std::system("sudo poweroff");
        if (ret != 0) {
            std::cerr << "Failed to execute poweroff command." << std::endl;
        }
    }

    return 0;
}