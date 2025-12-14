// EncoderGrpcClient.h
#ifndef ENCODER_GRPC_CLIENT_H
#define ENCODER_GRPC_CLIENT_H

#include <grpcpp/grpcpp.h>
#include "velodrome.grpc.pb.h"
#include "EncodeWorker.h"
#include <thread>
#include <atomic>
#include <mutex>
#include <optional>

using grpc::Channel;
using grpc::ClientContext;
using grpc::ClientReaderWriter;
using SpeedPlayer::Protos::EncoderService;
using SpeedPlayer::Protos::EncoderState;
using SpeedPlayer::Protos::ServerState;

class EncoderGrpcClient {
public:
    EncoderGrpcClient(std::shared_ptr<Channel> channel, EncodeWorker& worker, std::string name);
    ~EncoderGrpcClient();

    void Start();
    void Stop();

    // EncodeWorker가 실제 하드웨어 상태 변화를 알려줄 때 호출
    void UpdateLocalRecordingState(bool isRecording, const std::string& fileName = "");

    // (선택) 주기적으로 상태 보고하고 싶으면 호출
    void ReportState(bool isError = false, const std::string& errorMsg = "");
    void SetShutdownHandler(std::function<void(bool)> handler) {
        shutdown_handler_ = handler;
    }
private:
    void AsyncCompleteRpc();
    void HandleServerState(const ServerState& remote);

private:
    std::function<void(bool)> shutdown_handler_;
    std::unique_ptr<EncoderService::Stub> stub_;
    EncodeWorker& worker_;
    std::string encoder_name;

    std::shared_ptr<ClientReaderWriter<EncoderState, ServerState>> stream_;
    std::unique_ptr<ClientContext> context_;
    std::thread client_thread_;
    std::atomic<bool> running_{false};

    // 송신/스트림 보호
    std::mutex stream_mutex_;

    // 로컬 실제 상태
    std::atomic<bool> is_recording_{false};
    std::mutex state_mutex_;
    std::string current_recording_file_;

    // 서버 상태 캐시(엣지 판정용)
    bool has_baseline_{false};
    struct CachedServerState {
        uint64_t state_version = 0;
        bool should_record = false;
        std::string recording_file_name;
        uint64_t reset_trigger = 0;
        uint64_t start_game_trigger = 0;
        std::string round_info;
        std::string lap_text;
        std::string corner_text;
        std::string last200m_text;
        std::string update_corner = "";
    } last_state_;

    std::queue<EncoderState> state_queue_;
    std::mutex queue_mutex_;
    std::condition_variable queue_cv_;
    std::thread sender_thread_; // 송신 전용 스레드

    void AsyncSenderLoop(); // 송신 루프 함수
};

#endif
