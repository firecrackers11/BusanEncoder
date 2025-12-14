#include "TextOverlayProcessor.h"
#include <iostream>
#include <iomanip>
#include <sstream>
#include <ctime>

TextOverlayProcessor::TextOverlayProcessor(const AppSettings& settings)
    : _appSettings(settings),
      _textRenderer(settings.width, settings.height)
{
    // 현재 날짜 설정
    _raceDate = getCurrentDate();
    
    // 초기 텍스트 설정
    _raceInfo.text = "2025/05/01 05-05-05 00:00.00";
    _lapTimeInfo.text = "00:00.00";
    _finishTimeInfo.text = "00.00";
    _raceLapInfoText = "05-05-05";

    // 텍스트 렌더러에 텍스트 추가
    _cameraTextId = _textRenderer.addText(
        _appSettings.cameraAlias, 50, 20,
        SkColorSetRGB(255, 255, 255),
        SkColorSetRGB(0, 0, 0)
    );
    
    _elapsedTimeTextId = _textRenderer.addText(
        "", 450, 20,
        SkColorSetRGB(255, 255, 255),
        SkColorSetRGB(0, 0, 0)
    );
    
    _lapTimeTextId = _textRenderer.addText(
        "", 400, 130,
        SkColorSetRGB(255, 255, 255),
        SkColorSetRGB(0, 0, 0)
    );
    
    _last200mTextId = _textRenderer.addText(
        "", 1200, 130,
        SkColorSetRGB(255, 255, 255),
        SkColorSetRGB(0, 0, 0)
    );

    _recordingTextId = _textRenderer.addText(
        "REC", 1800, 20,
        SkColorSetRGB(255, 0, 0),
        SkColorSetRGB(0, 0, 0)
    );
}

TextOverlayProcessor::~TextOverlayProcessor() {
}

std::string TextOverlayProcessor::getCurrentDate() {
    auto now = std::chrono::system_clock::now();
    auto time = std::chrono::system_clock::to_time_t(now);
    std::tm* tm = std::localtime(&time);
    
    std::ostringstream oss;
    oss << std::setfill('0')
        << (tm->tm_year + 1900) << "/"
        << std::setw(2) << (tm->tm_mon + 1) << "/"
        << std::setw(2) << tm->tm_mday;
    
    return oss.str();
}

std::string TextOverlayProcessor::formatTime(long frameIndex) {
    // 1. 프레임 인덱스를 밀리초로 변환
    // 50fps 기준이므로 1프레임당 20ms (0 -> 0ms, 1 -> 20ms, 2 -> 40ms ...)
    long totalMs = frameIndex * 20;

    // 2. 분, 초 계산
    int minutes = static_cast<int>(totalMs / 60000);
    int seconds = static_cast<int>((totalMs % 60000) / 1000);

    // 3. 센티초(1/100초) 계산
    // 예: 20ms -> 20 % 1000 = 20 -> 20 / 10 = 2 (.02)
    // 예: 40ms -> 40 % 1000 = 40 -> 40 / 10 = 4 (.04)
    int centiseconds = static_cast<int>((totalMs % 1000) / 10);
    
    std::ostringstream oss;
    oss << std::setfill('0')
        << std::setw(2) << minutes << ":"
        << std::setw(2) << seconds << "."
        << std::setw(2) << centiseconds;
    
    return oss.str();
}

bool updated = false;
uint8_t* TextOverlayProcessor::processGameOverlay(uint8_t* buffer, size_t size) {
    try {
        // 텍스트 내용 업데이트
        _textRenderer.updateText(_elapsedTimeTextId, _raceInfo.text);
        _textRenderer.updateText(_lapTimeTextId, _lapTimeInfo.text);
        _textRenderer.updateText(_last200mTextId, _finishTimeInfo.text);

        // [중요] 게임 정보들 켜기
        _textRenderer.setTextVisibility(_elapsedTimeTextId, true);
        // 조건부 표시 항목들은 현재 상태에 따름
        _textRenderer.setTextVisibility(_lapTimeTextId, !_lapTimeInfo.text.empty());
        _textRenderer.setTextVisibility(_last200mTextId, !_finishTimeInfo.text.empty());

        // [중요] REC 텍스트는 끄기 (녹화본에 안 남기기 위해)
        _textRenderer.setTextVisibility(_recordingTextId, false);

        // 버퍼에 그리기
        _textRenderer.applyTextToUYVY(buffer, size);

        return buffer;
    } catch (const std::exception& e) {
        std::cerr << "Error processing game overlay: " << e.what() << std::endl;
        return buffer;
    }
}

// 2. REC 표시만 덧그리기
uint8_t* TextOverlayProcessor::processRecStatus(uint8_t* buffer, size_t size) {
    if (!_isRecording) return buffer; // 녹화 중 아니면 아무것도 안함

    try {
        // [중요] 게임 정보 텍스트 ID들을 모두 끔 (이미 그려져 있으므로 중복 렌더링 방지)
        //_textRenderer.setTextVisibility(_elapsedTimeTextId, false);
        //_textRenderer.setTextVisibility(_lapTimeTextId, false);
        //_textRenderer.setTextVisibility(_last200mTextId, false);

        // [중요] REC 텍스트만 켜기
        _textRenderer.setTextVisibility(_recordingTextId, true);

        // 기존 버퍼 위에 덧그리기
        _textRenderer.applyTextToUYVY(buffer, size);

        // (선택사항) 다음 프레임을 위해 가시성 상태 복구 로직이 필요할 수 있으나,
        // 어차피 processGameOverlay가 호출될 때 다시 설정하므로 생략 가능합니다.

        return buffer;
    } catch (const std::exception& e) {
        return buffer;
    }
}

void TextOverlayProcessor::setRaceElapsedtime(long time) {
    _raceElapsedTime = time;
    setRaceLapInfoInternal();
}

void TextOverlayProcessor::incrementRaceElapsedTime() {
    setRaceLapInfoInternal();
}

void TextOverlayProcessor::setRaceLapInfo(int round, int totalLaps, int lapsCount) {
    std::ostringstream oss;
    oss << std::setfill('0')
        << std::setw(2) << round << "/"
        << std::setw(2) << totalLaps << "/"
        << std::setw(2) << lapsCount;
    
    _raceLapInfoText = oss.str();
    setRaceLapInfoInternal();
}

void TextOverlayProcessor::setRaceLapInfo(const std::string& text) {
    _raceLapInfoText = text;
    setRaceLapInfoInternal();
}

void TextOverlayProcessor::setRaceLapTime(const std::string& lapTime) {
    _textRenderer.setTextVisibility(_lapTimeTextId, !lapTime.empty());
    _lapTimeInfo.text = lapTime;
}

void TextOverlayProcessor::setLast200mTime(const std::string& last200mTime) {
    _textRenderer.setTextVisibility(_last200mTextId, !last200mTime.empty());
    _finishTimeInfo.text = last200mTime;
}

void TextOverlayProcessor::clearElapsedTime() {
    _raceElapsedTime = 0;
}

void TextOverlayProcessor::clearRaceLapInfo() {
    _raceElapsedTime = 0;
    _raceLapInfoText.clear();
    _raceInfo.text.clear();
}

void TextOverlayProcessor::clearRaceLapTime() {
    _textRenderer.setTextVisibility(_lapTimeTextId, false);
    _lapTimeInfo.text.clear();
}

void TextOverlayProcessor::clearLast200mTime() {
    _textRenderer.setTextVisibility(_last200mTextId, false);
    _finishTimeInfo.text.clear();
}

void TextOverlayProcessor::setRaceLapInfoInternal() {
    _textRenderer.setTextVisibility(_elapsedTimeTextId, true);
    std::string elapsedTime = formatTime(_raceElapsedTime);
    
    std::ostringstream oss;

    // 날짜 + 공백
    //oss << _raceDate << "   ";

    // [수정 부분]
    // RR-LL-CC는 "00-00-00" 형태이므로 총 8글자입니다.
    // std::setw(8)을 주면, 문자열이 비어있을 때 자동으로 공백 8칸을 채워줍니다.
    // 정렬을 위해 std::left(왼쪽 정렬) 혹은 std::right(오른쪽 정렬)를 명시해도 좋으나,
    // 꽉 차거나 비어있는 경우엔 기본 동작만으로 충분합니다.
    oss << "   " << std::setw(8) << _raceLapInfoText;

    // 공백 + 시간
    oss << "   " << elapsedTime;

    _raceInfo.text = oss.str();
}
