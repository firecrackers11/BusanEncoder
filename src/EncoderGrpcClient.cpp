#include "EncoderGrpcClient.h"
#include <iostream>

EncoderGrpcClient::EncoderGrpcClient(std::shared_ptr<Channel> channel, EncodeWorker& worker)
    : stub_(EncoderService::NewStub(channel)), worker_(worker), running_(false) {}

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
    // event.set_encoder_name("CAM_1"); // 필요 시 설정
    
    // 서버(재생기)로 이벤트 전송
    if (!stream_->Write(event)) {
        std::cerr << "[gRPC] Failed to write event." << std::endl;
        // 연결이 끊긴 경우 처리가 필요할 수 있음
    }
}

void EncoderGrpcClient::AsyncCompleteRpc() {
    while (running_) {
        std::cout << "[gRPC] Connecting to Player..." << std::endl;
        
        context_ = std::make_unique<ClientContext>();
        // 양방향 스트림 연결 시도
        stream_ = stub_->ConnectStream(context_.get());
        
        // 연결 성공 시 초기 이벤트 전송
        SendEvent(EncoderEvent::connected, "Encoder Connected");

        EncoderCommand command;
        // Read()는 블로킹 함수입니다. 서버에서 메시지가 올 때까지 대기합니다.
        while (running_ && stream_->Read(&command)) {
            std::cout << "[gRPC] Command Received: " << command.command_type() << std::endl;

            // Proto 커맨드를 EncodeWorker 커맨드로 변환
            // [cite: 7, 8] Proto 정의에 따른 커맨드 매핑
            switch (command.command_type()) {
                case EncoderCommand::START_RECORDING:
                    std::cout << " -> Action: Start Recording" << std::endl;
                    worker_.pushCommand(
                        {
                            .type = Command::START_RECORDING,
                            .recording_file_name = command.recording_file_name()
                        });
                    break;
                    
                case EncoderCommand::STOP_RECORDING:
                    std::cout << " -> Action: Stop Recording" << std::endl;
                    worker_.pushCommand({Command::STOP_RECORDING});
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
                    std::cout << " -> Action: Remote Shutdown Requested" << std::endl;

                    // 메인 스레드에 알림 (true: PC 전원도 꺼라)
                    if (shutdown_handler_) {
                        shutdown_handler_(true);
                    }
                    running_ = false; // 루프 탈출
                    break;
                
                // 필요한 경우 UPDATE_CORNER 등 추가 구현
                default:
                    std::cout << " -> Unknown Command Type" << std::endl;
                    break;
            }
        }

        if (running_) {
            std::cerr << "[gRPC] Stream disconnected. Retrying in 3 seconds..." << std::endl;
            std::this_thread::sleep_for(std::chrono::seconds(3));
            
            std::lock_guard<std::mutex> lock(stream_mutex_);
            stream_ = nullptr; // 스트림 초기화
        }
    }
}