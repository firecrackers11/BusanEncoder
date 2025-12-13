#include "EncoderGrpcClient.h"
#include <iostream>
#include "spdlog/spdlog.h"
#include "spdlog/sinks/rotating_file_sink.h" // 파일 용량 제한 및 순환 저장

EncoderGrpcClient::EncoderGrpcClient(std::shared_ptr<Channel> channel, EncodeWorker& worker, std::string name)
    : stub_(EncoderService::NewStub(channel)), worker_(worker), running_(false), encoder_name(name) {}

EncoderGrpcClient::~EncoderGrpcClient() {
    Stop();
}

void EncoderGrpcClient::Start() {
    if (running_) return;
    running_ = true;
    
    // 명령 수신을 위한 백그라운드 스레드 시작
    client_thread_ = std::thread(&EncoderGrpcClient::AsyncCompleteRpc, this);
}

void EncoderGrpcClient::Stop() {
    if (!running_) return;
    running_ = false;

    // 컨텍스트 취소로 블로킹 해제
    if (context_) {
        context_->TryCancel();
    }
    
    if (client_thread_.joinable()) {
        client_thread_.join();
    }
}

void EncoderGrpcClient::SendEvent(EncoderEvent::EventType type, const std::string& msg) {
    std::lock_guard<std::mutex> lock(stream_mutex_);
    if (!stream_) return;

    EncoderEvent event;
    event.set_type(type);
    event.set_message(msg);
    event.set_encoder_name(encoder_name);
    
    // 서버(재생기)로 이벤트 전송
    if (!stream_->Write(event)) {
        spdlog::error("[gRPC] Failed to write event.");
        // 연결이 끊긴 경우 처리가 필요할 수 있음
    }
}

void EncoderGrpcClient::AsyncCompleteRpc() {
    while (running_) {
        spdlog::info("[gRPC] Connecting to Player...");

        context_ = std::make_unique<ClientContext>();
        {
            std::lock_guard<std::mutex> lock(stream_mutex_);
            stream_ = stub_->ConnectStream(context_.get());
        }

        SendEvent(EncoderEvent::connected, "Encoder Connected");

        // 🔹 이 시점에 “내 현재 상태”를 서버에 알림
        SendStatusReport();

        EncoderCommand command;
        // Read()는 블로킹 함수입니다. 서버에서 메시지가 올 때까지 대기합니다.
        while (running_ && stream_->Read(&command)) {
            spdlog::info("[gRPC] Command Received: " + command.command_type());

            // Proto 커맨드를 EncodeWorker 커맨드로 변환
            // [cite: 7, 8] Proto 정의에 따른 커맨드 매핑
            switch (command.command_type()) {
                case EncoderCommand::START_RECORDING:
                    spdlog::info(" -> Action: Start Recording");
                    UpdateLocalRecordingState(true, command.recording_file_name());
                    worker_.pushCommand(
                        {
                            .type = Command::START_RECORDING,
                            .recording_file_name = command.recording_file_name()
                        });
                    break;

                case EncoderCommand::STOP_RECORDING:
                    spdlog::info(" -> Action: Stop Recording");
                    UpdateLocalRecordingState(false);
                    worker_.pushCommand({ Command::STOP_RECORDING });
                    break;

                case EncoderCommand::RESET_GAME:
                    worker_.pushCommand(
                        {
                        .type = Command::RESET_GAME,
                        .text_data = command.text_data()
                        });
                    break;

                case EncoderCommand::START_GAME:
                    worker_.pushCommand({Command::START_GAME});
                    break;

                case EncoderCommand::END_GAME:
                    worker_.pushCommand({Command::STOP_GAME});
                    break;

                case EncoderCommand::UPDATE_CORNER:
                    worker_.pushCommand(
                        {
                            .type = Command::UPDATE_CORNER,
                            .text_data = command.text_data()
                        });
                    break;

                case EncoderCommand::UPDATE_LAP_TEXT:
                    worker_.pushCommand(
                        {
                        .type = Command::UPDATE_LAP_TEXT,
                        .text_data = command.text_data()
                        });
                    break;

                case EncoderCommand::UPDATE_LAST200M:
                    worker_.pushCommand(
                        {
                        .type = Command::UPDATE_LAST200M,
                        .text_data = command.text_data()
                        });
                    break;

                case EncoderCommand::POWER_OFF: //  99번
                    spdlog::info(" -> Action: Remote Shutdown Requested");

                    // 메인 스레드에 알림 (true: PC 전원도 꺼라)
                    if (shutdown_handler_) {
                        shutdown_handler_(true);
                    }
                    running_ = false; // 루프 탈출
                    break;
                
                // 필요한 경우 UPDATE_CORNER 등 추가 구현
                default:
                    spdlog::error(" -> Unknown Command Type");
                    break;
            }
        }

        // 재연결을 위한 정리
        {
            std::lock_guard<std::mutex> lock(stream_mutex_);
            stream_.reset();
        }

        if (running_) {
            spdlog::info("[gRPC] Stream disconnected. Retrying in 3 seconds...");
            std::this_thread::sleep_for(std::chrono::milliseconds(500));
            
            std::lock_guard<std::mutex> lock(stream_mutex_);
            stream_ = nullptr; // 스트림 초기화
        }
    }
}

void EncoderGrpcClient::UpdateLocalRecordingState(bool isRecording, const std::string& fileName)
{
    is_recording_.store(isRecording, std::memory_order_relaxed);
    std::lock_guard<std::mutex> lock(state_mutex_);
    if (isRecording)
        current_recording_file_ = fileName;
    else
        current_recording_file_.clear();
}

void EncoderGrpcClient::SendStatusReport()
{
    // std::lock_guard<std::mutex> lock(stream_mutex_);
    // if (!stream_)
    //     return;
    //
    // EncoderEvent ev;
    // ev.set_type(EncoderEvent::STATUS_REPORT);          // proto에 추가한 enum
    // ev.set_encoder_name(encoder_name);
    //
    // bool recording = is_recording_.load(std::memory_order_relaxed);
    // ev.set_is_recording(recording);
    //
    // {
    //     std::lock_guard<std::mutex> stateLock(state_mutex_);
    //     if (recording && !current_recording_file_.empty())
    //         ev.set_recording_file_name(current_recording_file_);
    // }
    //
    // if (!stream_->Write(ev))
    //     spdlog::error("[gRPC] Failed to write STATUS_REPORT");
    // else
    //     spdlog::info("[gRPC] STATUS_REPORT sent (recording={}, file={})",
    //                  recording,
    //                  recording ? current_recording_file_ : "");
}