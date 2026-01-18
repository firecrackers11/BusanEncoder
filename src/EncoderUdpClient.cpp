#include "EncoderUdpClient.h"
#include <iostream>
#include <cstring>
#include <unistd.h>
#include <arpa/inet.h>
#include <sys/socket.h>
#include "spdlog/spdlog.h"

EncoderUdpClient::EncoderUdpClient(EncodeWorker& worker, std::string name)
    : worker_(worker), running_(false), encoder_name(name) {}

EncoderUdpClient::~EncoderUdpClient() {
    Stop();
}

void EncoderUdpClient::Start() {
    if (running_) return;
    running_ = true;

    // UDP 수신 스레드 시작
    receiver_thread_ = std::thread(&EncoderUdpClient::UdpReceiverLoop, this);
}

void EncoderUdpClient::Stop() {
    if (!running_) return;
    running_ = false;

    // 소켓을 닫아서 recvfrom 블로킹을 깸
    if (sockfd_ >= 0) {
        shutdown(sockfd_, SHUT_RDWR);
        close(sockfd_);
        sockfd_ = -1;
    }

    if (receiver_thread_.joinable()) receiver_thread_.join();
}

// [UDP 수신 루프] - gRPC의 AsyncCompleteRpc 대체
void EncoderUdpClient::UdpReceiverLoop() {
    // 1. 소켓 생성
    sockfd_ = socket(AF_INET, SOCK_DGRAM, 0);
    if (sockfd_ < 0) {
        spdlog::error("[UDP] Failed to create socket");
        return;
    }

    // 2. 주소 바인딩 (0.0.0.0:50051)
    struct sockaddr_in addr;
    std::memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    addr.sin_port = htons(port_);

    // 3. SO_REUSEADDR (빠른 재시작을 위해 필수)
    int reuse = 1;
    if (setsockopt(sockfd_, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse)) < 0) {
        spdlog::warn("[UDP] setsockopt(SO_REUSEADDR) failed");
    }

    if (bind(sockfd_, (struct sockaddr*)&addr, sizeof(addr)) < 0) {
        spdlog::error("[UDP] Bind failed. Port {} might be in use.", port_);
        close(sockfd_);
        return;
    }

    spdlog::info("[UDP] Receiver started on port {}", port_);

    // 4. 수신 루프
    char buffer[65536]; // UDP 최대 사이즈(64k) 고려 넉넉하게
    struct sockaddr_in sender_addr;
    socklen_t addr_len = sizeof(sender_addr);

    has_baseline_ = false;
    last_state_ = CachedServerState(); // 0으로 초기화

    while (running_) {
        // [Blocking] 데이터 올 때까지 대기
        // * 선이 뽑혀도 에러 안 남. 그냥 기다림.
        // * 스위치 켜지면 즉시 리턴됨.
        int len = recvfrom(sockfd_, buffer, sizeof(buffer), 0, (struct sockaddr*)&sender_addr, &addr_len);

        if (len < 0) {
            if (running_) spdlog::error("[UDP] recvfrom error");
            break; // Stop() 호출 시 여기서 탈출
        }

        // 5. Protobuf 역직렬화
        ServerState remote;
        if (!remote.ParseFromArray(buffer, len)) {
            spdlog::warn("[UDP] Failed to parse Protobuf message (len={})", len);
            continue;
        }

        // [중요] 버전 체크 (Time Ticks 기반)
        // 내 로컬 버전보다 낮거나 같으면(오래된 패킷) 무시 -> 순서 뒤집힘 방지
        // (ServerState.proto 의 state_version을 int64로 변경했다고 가정)
        long long ver = remote.state_version();

        if (has_baseline_ && ver <= last_state_.state_version) {
            // 이미 최신 상태를 가지고 있음 (중복 패킷 or 순서 꼬임)
            continue;
        }

        // [초기 상태 처리] gRPC 때와 동일한 로직
        if (!has_baseline_) {
            last_state_.state_version = ver;
            last_state_.should_record = remote.should_record();
            last_state_.recording_file_name = remote.recording_file_name();
            last_state_.reset_trigger = remote.reset_trigger();
            last_state_.start_game_trigger = remote.start_game();
            last_state_.round_info = remote.round_info();
            last_state_.lap_text = remote.lap_text();
            last_state_.last200m_text = remote.last200m_text();
            last_state_.update_corner = remote.update_corner();

            has_baseline_ = true;
            spdlog::info("[UDP] Baseline state received. version={}", ver);

            // continue; // <--- [선택] gRPC처럼 첫 상태 동작 안 하게 하려면 주석 해제

            // [권장] UDP는 언제 붙을지 모르므로(중간 난입),
            // Baseline이라도 중요한 상태(녹화 중 여부)는 동기화하는 게 좋음.
            if (remote.should_record() != is_recording_.load()) {
                 if (remote.should_record()) {
                    worker_.pushCommand({
                        .type = Command::START_RECORDING,
                        .recording_file_name = remote.recording_file_name()
                    });
                 } else {
                    worker_.pushCommand({ Command::STOP_RECORDING });
                 }
            }
            // 그 외 Trigger는 스킵 (갑자기 게임 리셋되면 안 되니까)
            continue;
        }

        HandleServerState(remote);
    }

    spdlog::info("[UDP] Receiver loop finished.");
}

void EncoderUdpClient::HandleServerState(const ServerState& remote) {
    // 1) Recording: 상태 변화(Edge) 감지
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

    // 2) Trigger류: 카운터 증가만 처리
    if (remote.reset_trigger() > last_state_.reset_trigger) {
        spdlog::info(" -> Trigger: Reset Game");
        worker_.pushCommand({ .type = Command::RESET_GAME, .text_data = remote.round_info() });
    }

    if (remote.start_game() > last_state_.start_game_trigger) {
        spdlog::info(" -> Trigger: Start Game");
        worker_.pushCommand({ Command::START_GAME });
    }

    // 3) 텍스트/정보 업데이트 (값이 다르면 업데이트)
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
        // 셧다운 로직
    }

    // 4) 캐시 갱신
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

// [빈 함수 유지] - 컴파일 에러 방지용 (사용 안 함)
void EncoderUdpClient::ReportState(bool, const std::string&) {}

void EncoderUdpClient::UpdateLocalRecordingState(bool isRecording, const std::string& fileName) {
    is_recording_.store(isRecording, std::memory_order_relaxed);
    std::lock_guard<std::mutex> lock(state_mutex_);
    if (isRecording) current_recording_file_ = fileName;
    else current_recording_file_.clear();
}