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
    // 생성자: 접속할 서버 주소(재생기 IP:Port)와 워커 참조
    EncoderGrpcClient(std::shared_ptr<Channel> channel, EncodeWorker& worker, std::string name);
    ~EncoderGrpcClient();

    // gRPC 통신 시작 (별도 스레드에서 실행됨)
    void Start();

    // gRPC 통신 종료
    void Stop();

    // 인코더 상태 전송 (EncodeWorker에서 호출)
    void SendEvent(EncoderEvent::EventType type, const std::string& msg = "");

    // 종료 핸들러 설정 (bool 파라미터: true면 PC 전원 끄기)
    void SetShutdownHandler(std::function<void(bool)> handler) {
        shutdown_handler_ = handler;
    }

private:
    // 서버로부터 명령을 수신하는 루프
    void AsyncCompleteRpc();

    std::unique_ptr<EncoderService::Stub> stub_;
    EncodeWorker& worker_;

    std::shared_ptr<ClientReaderWriter<EncoderEvent, EncoderCommand>> stream_;
    std::unique_ptr<ClientContext> context_;

    std::thread client_thread_;
    std::atomic<bool> running_;
    std::mutex stream_mutex_; // Write 동시성 제어용
    std::string encoder_name;

    std::function<void(bool)> shutdown_handler_;
};

#endif // ENCODER_GRPC_CLIENT_H