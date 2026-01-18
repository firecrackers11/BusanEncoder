#pragma once

#include <thread>
#include <atomic>
#include <mutex>
#include <string>
#include <netinet/in.h>

#include "EncodeWorker.h"
#include "velodrome.pb.h" // [수정] 파일명 확인 (protos/velodrome.pb.h 일수도 있음)

// [핵심 수정] 네임스페이스 사용 선언
using SpeedPlayer::Protos::ServerState;

// 마지막으로 받은 서버 상태 캐싱
struct CachedServerState {
    long long state_version = 0;
    bool should_record = false;
    std::string recording_file_name;
    int reset_trigger = 0;
    int start_game_trigger = 0;
    std::string round_info;
    std::string lap_text;
    std::string last200m_text;
    std::string update_corner;
};

class EncoderUdpClient {
public:
    EncoderUdpClient(EncodeWorker& worker, std::string name);
    ~EncoderUdpClient();

    void Start();
    void Stop();

    void UpdateLocalRecordingState(bool isRecording, const std::string& fileName);

    // [옵션] 셧다운 핸들러 (main.cpp 에러 방지용)
    // 필요하다면 구현, 아니면 main.cpp에서 호출 제거
    // void SetShutdownHandler(std::function<void(bool)> handler) { ... }

    // [빈 함수] 컴파일 호환용
    void ReportState(bool isError, const std::string& errorMsg);

private:
    void UdpReceiverLoop();
    void HandleServerState(const ServerState& remote);

private:
    EncodeWorker& worker_;
    std::string encoder_name;

    std::atomic<bool> running_;
    std::thread receiver_thread_;

    int sockfd_ = -1;
    const int port_ = 50100;

    CachedServerState last_state_;
    bool has_baseline_ = false;

    std::atomic<bool> is_recording_{false};
    std::string current_recording_file_;
    std::mutex state_mutex_;
};