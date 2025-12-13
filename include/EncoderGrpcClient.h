#ifndef ENCODER_GRPC_CLIENT_H
#define ENCODER_GRPC_CLIENT_H

#include <grpcpp/grpcpp.h>
#include "velodrome.grpc.pb.h"
#include "EncodeWorker.h"
#include <thread>
#include <atomic>
#include <mutex>

using grpc::Channel;
using grpc::ClientContext;
using grpc::ClientReaderWriter;
using SpeedPlayer::Protos::EncoderService;
using SpeedPlayer::Protos::EncoderCommand;
using SpeedPlayer::Protos::EncoderEvent;

class EncoderGrpcClient {
public:
    EncoderGrpcClient(std::shared_ptr<Channel> channel, EncodeWorker& worker, std::string name);
    ~EncoderGrpcClient();

    void Start();
    void Stop();

    void SendEvent(EncoderEvent::EventType type, const std::string& msg = "");

    void SetShutdownHandler(std::function<void(bool)> handler) {
        shutdown_handler_ = handler;
    }

private:
    void AsyncCompleteRpc();

    // 🔹 연결 직후/필요시 서버에 현재 상태를 보고
    void SendStatusReport();

    // 🔹 로컬에서 녹화 상태를 기억해 두기
    void UpdateLocalRecordingState(bool isRecording, const std::string& fileName = {});

    std::unique_ptr<EncoderService::Stub> stub_;
    EncodeWorker& worker_;

    std::shared_ptr<ClientReaderWriter<EncoderEvent, EncoderCommand>> stream_;
    std::unique_ptr<ClientContext> context_;

    std::thread client_thread_;
    std::atomic<bool> running_;
    std::mutex stream_mutex_;
    std::string encoder_name;

    std::function<void(bool)> shutdown_handler_;

    // 🔹 상태 보고용
    std::atomic<bool> is_recording_{false};
    std::mutex state_mutex_;
    std::string current_recording_file_;
};

#endif // ENCODER_GRPC_CLIENT_H