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
    sender_thread_ = std::thread(&EncoderGrpcClient::AsyncSenderLoop, this);
}

void EncoderGrpcClient::Stop() {
    if (!running_) return;
    running_ = false;

    queue_cv_.notify_all();

    // 컨텍스트 취소로 블로킹 해제
    if (context_) {
        context_->TryCancel();
    }

    if (client_thread_.joinable()) client_thread_.join();
    if (sender_thread_.joinable()) sender_thread_.join();
}

void EncoderGrpcClient::ReportState(bool isError, const std::string& errorMsg) {
    // [임시 디버깅용] 서버 전송 차단
    // 여기서 바로 리턴하여 gRPC Write로 인한 락/블로킹 가능성을 원천 봉쇄합니다.
    return;
    // 뮤텍스 제거: stream_mutex_는 여기서 필요 없음

    EncoderState state;
    state.set_encoder_name(encoder_name); //
    state.set_is_recording(is_recording_.load(std::memory_order_relaxed));

    {
        std::lock_guard<std::mutex> stateLock(state_mutex_);
        if (!current_recording_file_.empty()) {
            state.set_recording_file_name(current_recording_file_);
        }
    }

    if (isError) {
        state.set_recording_fail(true);
        state.set_error_message(errorMsg);
    }

    // [수정] 큐에 넣고 끝냄 (매우 빠름)
    {
        std::lock_guard<std::mutex> lock(queue_mutex_);
        // 큐가 너무 커지면(서버가 죽었을 때) 오래된 데이터 버리기 (옵션)
        if (state_queue_.size() > 10) {
            state_queue_.pop();
        }
        state_queue_.push(state);
    }
    queue_cv_.notify_one();
}

void EncoderGrpcClient::AsyncSenderLoop() {
    while (running_) {
        EncoderState state;

        // 1. 큐에서 데이터 꺼내기 (데이터 없으면 대기)
        {
            std::unique_lock<std::mutex> lock(queue_mutex_);
            queue_cv_.wait(lock, [this]{ return !state_queue_.empty() || !running_; });

            if (!running_) break;

            state = state_queue_.front();
            state_queue_.pop();
        }

        // 2. gRPC 전송 (여기서 블로킹되어도 인코더/NDI는 안전함)
        std::shared_ptr<ClientReaderWriter<EncoderState, ServerState>> current_stream;
        {
            std::lock_guard<std::mutex> lock(stream_mutex_);
            current_stream = stream_;
        }

        if (current_stream) {
            // WriteOptions를 사용하여 버퍼링 힌트를 줄 수도 있음
            if (!current_stream->Write(state)) {
                spdlog::error("[gRPC] Failed to send state (Write returned false)");
                // 연결이 끊긴 것으로 간주, 필요시 stream_ 초기화 로직 등
            }
        }
    }
}

void EncoderGrpcClient::AsyncCompleteRpc() {
    while (running_) {
        has_baseline_ = false;             // 초기 상태 수신 대기 모드로 리셋
        last_state_ = CachedServerState(); // 버전 정보를 0으로 초기화

        spdlog::info("[gRPC] Connecting to Player...");

        context_ = std::make_unique<ClientContext>();

        // 1. 양방향 스트림 연결 시도
        std::shared_ptr<ClientReaderWriter<EncoderState, ServerState>> stream;
        {
            std::lock_guard<std::mutex> lock(stream_mutex_);
            stream = stub_->ConnectStream(context_.get());
            stream_ = stream; // 멤버 변수에 저장 (SendEvent용)
        }

        if (!stream) {
            spdlog::error("[gRPC] Failed to connect. Retrying...");
            std::this_thread::sleep_for(std::chrono::milliseconds(500));
            continue;
        }

        // 2. 연결 성공: 내 정보(EncoderState) 최초 전송
        // TODO. 2025.12.14
        // 인코더가 죽는 문제가 있어서 임시로 주석처리한다.
        EncoderState myState;
        myState.set_encoder_name(encoder_name);
        myState.set_is_recording(is_recording_.load()); // 현재 실제 하드웨어 상태
        stream->Write(myState);

        spdlog::info("[gRPC] Stream established. Waiting for ServerState...");

        // 3. 서버 상태 수신 루프 (Read는 블로킹)
        ServerState serverState;
        while (running_ && stream->Read(&serverState)) {
            // [핵심] 상태 처리 로직 위임
            if (!has_baseline_) {
                // 재연결 직후 첫 상태는 동작 금지 (자동화 방지)

                last_state_.state_version = serverState.state_version();
                last_state_.should_record = serverState.should_record();
                last_state_.recording_file_name = serverState.recording_file_name();
                last_state_.reset_trigger = serverState.reset_trigger();
                last_state_.start_game_trigger = serverState.start_game();
                last_state_.round_info = serverState.round_info();
                last_state_.lap_text = serverState.lap_text();
                last_state_.last200m_text = serverState.last200m_text();
                last_state_.update_corner = serverState.update_corner();

                has_baseline_ = true;
                spdlog::info("[gRPC] Baseline state received. version={}", last_state_.state_version);
                continue;
            }

            HandleServerState(serverState);
        }

        spdlog::warn("[gRPC] Stream disconnected.");

        {
            std::lock_guard<std::mutex> lock(stream_mutex_);
            stream_ = nullptr;
        }

        std::this_thread::sleep_for(std::chrono::milliseconds(200));
    }
}

void EncoderGrpcClient::UpdateLocalRecordingState(bool isRecording, const std::string& fileName)
{
    // 원자적 변수 업데이트
    is_recording_.store(isRecording, std::memory_order_relaxed);

    // 뮤텍스로 보호되는 파일명 업데이트
    std::lock_guard<std::mutex> lock(state_mutex_);
    if (isRecording)
        current_recording_file_ = fileName;
    else
        current_recording_file_.clear();
}

void EncoderGrpcClient::HandleServerState(const ServerState& remote) {
    // 1) 버전 중복 방지: 반드시 return
    const auto ver = remote.state_version();

    // 서버가 ver을 안 올리는 경우(0 고정 등) 대비:
    if (ver != 0 && ver <= last_state_.state_version) {
        return;
    }

    // 2) Recording: "서버 상태 변화(엣지)"만 반영
    if (remote.should_record() != last_state_.should_record) {
        if (remote.should_record()) {
            spdlog::info(" -> Edge: Start Recording requested");
            worker_.pushCommand({
                .type = Command::START_RECORDING,
                .recording_file_name = remote.recording_file_name()
            });
        } else {
            spdlog::info(" -> Edge: Stop Recording requested");
            worker_.pushCommand({ Command::STOP_RECORDING });
        }
    }

    // 3) Trigger류: 카운터 증가만 처리
    if (remote.reset_trigger() > last_state_.reset_trigger) {
        spdlog::info(" -> Trigger: Reset Game");
        worker_.pushCommand({ .type = Command::RESET_GAME, .text_data = remote.round_info() });
    }

    if (remote.start_game() > last_state_.start_game_trigger) {
        spdlog::info(" -> Trigger: Start Game");
        worker_.pushCommand({ Command::START_GAME });
    }

    if (remote.lap_text() != last_state_.lap_text) {
        worker_.pushCommand({ .type = Command::UPDATE_LAP_TEXT, .text_data = remote.lap_text() });
    }

    if (remote.round_info() != last_state_.round_info) {
        worker_.pushCommand({ .type = Command::UPDATE_ROUND_INFO, .text_data = remote.round_info() });
    }

    if (remote.last200m_text() != last_state_.last200m_text) {
        worker_.pushCommand({
            .type = Command::UPDATE_LAST200M,
            .text_data = remote.last200m_text()
        });
    }

    if (remote.update_corner() != last_state_.update_corner) {
        worker_.pushCommand({
            .type = Command::UPDATE_CORNER,
            .text_data = remote.update_corner()
        });
    }

    if (remote.power_off()) {
        // TODO. 셧다운 로직
    }

    // 5) 마지막으로 캐시 갱신
    last_state_.state_version = remote.state_version();
    last_state_.should_record = remote.should_record();
    last_state_.recording_file_name = remote.recording_file_name();
    last_state_.reset_trigger = remote.reset_trigger();
    last_state_.start_game_trigger = remote.start_game();
    last_state_.round_info = remote.round_info();
    last_state_.lap_text = remote.lap_text();
    last_state_.last200m_text = remote.last200m_text();
    last_state_.update_corner = remote.update_corner();
}