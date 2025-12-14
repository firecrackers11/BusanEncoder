#include "SubtitleRenderer.h"
#include "ConfigLoader.h"
#include <iostream>
#include <sstream>
#include <iomanip>

SubtitleRenderer::SubtitleRenderer() {

}

SubtitleRenderer::~SubtitleRenderer() {}

bool SubtitleRenderer::initialize(const AppSettings& settings) {
    // TODO: 폰트 초기화 (FreeType 등)
    // TODO: 렌더링 컨텍스트 초기화

    _textRenderer = std::make_unique<MultiPointTextToUYVY>(settings.width, settings.height, 70.0f);

    _processor.emplace(settings);
    _bufferSize = settings.width * settings.height * 2;
    std::vector<uint8_t> testBuffer(_bufferSize);
    // UYVY 검은색: Y=16, U=128, V=128 (limited range)
    for (size_t i = 0; i < _bufferSize; i += 4) {
        testBuffer[i] = 128;     // U
        testBuffer[i + 1] = 16;  // Y1
        testBuffer[i + 2] = 128; // V
        testBuffer[i + 3] = 16;  // Y2
    }

    const int marginX = 220;   // 폰트 크기에 따라 180~260 사이로 조정
    const int marginY = 20;

    const int x = settings.width - marginX;
    const int y = marginY;

    int recTextId = _textRenderer->addText(
        "REC",
        x, y,
        SkColorSetRGB(255, 0, 0),   // 빨간 REC
        SkColorSetRGB(0, 0, 0)      // 검정 외곽선
    ); // addText는 (text,x,y,색상) 형태 :contentReference[oaicite:3]{index=3}

    _textRenderer->setTextVisibility(recTextId, true);

    std::cout << "SubtitleRenderer initialized" << std::endl;
    return true;
}

void SubtitleRenderer::renderSubtitle(Frame* frame, long frameNumber, int64_t timestamp) {
    std::lock_guard<std::mutex> lock(dataMutex);
    long effectiveTimeIndex = isRacing ? frameNumber : 0;

    // 텍스트 프로세서에 시간 전달
    _processor->setRaceElapsedtime(effectiveTimeIndex);

    if (showLapTime) {
        auto now = std::chrono::steady_clock::now();
        auto diff = std::chrono::duration_cast<std::chrono::seconds>(now - lastLapTimeStartTime).count();
        if (diff < 3) { // 3초간만 출력
            _processor->setRaceLapTime(this->lapTime);
        } else {
            _processor->setRaceLapTime("");
            showLapTime = false; // 시간 지나면 끄기
        }
    }

    _processor->setRaceLapInfo(this->roundInfo);

    uint8_t* output = _processor->processGameOverlay(frame->data, _bufferSize);
    //std::string timeStr = formatTime(frameNumber, 30);
    //drawText(frame, timeStr, 50, 50);
}

// [추가] REC 상태만 그리는 함수
void SubtitleRenderer::renderRecStatus(uint8_t* data) {
    std::lock_guard<std::mutex> lock(dataMutex);
    _textRenderer->applyTextToUYVY(data, _bufferSize);
}

std::string SubtitleRenderer::formatTime(long frameNumber, int fps) {
    int totalSeconds = frameNumber / fps;
    int hours = totalSeconds / 3600;
    int minutes = (totalSeconds % 3600) / 60;
    int seconds = totalSeconds % 60;
    int frames = frameNumber % fps;
    
    std::ostringstream oss;
    oss << std::setfill('0') << std::setw(2) << hours << ":"
        << std::setfill('0') << std::setw(2) << minutes << ":"
        << std::setfill('0') << std::setw(2) << seconds << ":"
        << std::setfill('0') << std::setw(2) << frames;
    
    return oss.str();
}

void SubtitleRenderer::drawText(Frame* frame, const std::string& text, int x, int y) {
    // TODO: 실제 텍스트 그리기
    // - FreeType으로 텍스트 렌더링
    // - 프레임 버퍼에 블렌딩
}

void SubtitleRenderer::updateRoundInfo(const std::string& roundInfo) {
    std::lock_guard<std::mutex> lock(dataMutex); // [1] 여기서 락을 잡았습니다.

    // 프로세서 업데이트
    if (_processor) {
        this->roundInfo = roundInfo;
        _processor->setRaceLapInfo(roundInfo);
    }
}

void SubtitleRenderer::updateLapText(const std::string& lapInfo) {
    std::lock_guard<std::mutex> lock(dataMutex); // [1] 여기서 락을 잡았습니다.

    currentLapText = lapInfo;

    // [수정 전] triggerLapTime(lapInfo); -> 여기서 또 락을 잡으려다 데드락 발생!

    // [수정 후] 락이 이미 잡혀있으므로, 로직만 그대로 가져와서 실행합니다.
    this->lapTime = lapInfo;
    this->showLapTime = true;
    this->lastLapTimeStartTime = std::chrono::steady_clock::now();

    // 프로세서 업데이트
    if (_processor) {
        _processor->setRaceLapTime(currentLapText);
    }
}

void SubtitleRenderer::triggerLast200m(const std::string& recordTime) {
    std::lock_guard<std::mutex> lock(dataMutex);
    last200mText = recordTime;       // 결승선 통과 시간 텍스트
    showLast200m = true;             // 표시 플래그 ON
    _processor->setLast200mTime(last200mText);
}

void SubtitleRenderer::triggerLapTime(const std::string &lapTime) {
    std::lock_guard<std::mutex> lock(dataMutex);
    this->lapTime = lapTime;
    showLapTime = true;
    lastLapTimeStartTime = std::chrono::steady_clock::now(); // 타이머 시작
}

void SubtitleRenderer::reset(const std::string& roundInfo) {
    std::lock_guard<std::mutex> lock(dataMutex); // 잠금

    isRacing = false;

    // 1. Elapsed Time은 00:00.00 (렌더링 시 gameStarted 여부로 처리하거나 여기서 변수 초기화)
    // 2. Lap Info 숨김
    //showLapInfo = false;

    // 3. Last 200m 숨김
    showLast200m = false;
    showLapTime = false;
    _processor->clearRaceLapTime();
    _processor->clearElapsedTime();
    _processor->clearLast200mTime();
    _processor->setRaceLapInfo(roundInfo);
    this->roundInfo = roundInfo;
}

void SubtitleRenderer::startGame() {
    std::lock_guard<std::mutex> lock(dataMutex);
    isRacing = true;
    showLapInfo = true; // 경기 시작 시 정보 표시
}
