#ifndef TEXT_OVERLAY_PROCESSOR_H
#define TEXT_OVERLAY_PROCESSOR_H

#include <string>
#include <chrono>
#include <cstdint>
#include "MultiPointTextToUYVY.h"
#include "TextOverlayInfo.h"

struct AppSettings {
    double frameRate = 50;
    std::string cameraAlias = "CAM1";
    int width = 1920;
    int height = 1080;
    std::string recordingRoot = "/mnt/recording_data";
};

class TextOverlayProcessor {
public:
    TextOverlayProcessor(const AppSettings& settings);
    ~TextOverlayProcessor();
    
    // 프레임 처리
    // 기존 processFrame 대신 아래 두 개로 분리하여 사용하는 것을 권장합니다.
    uint8_t* processGameOverlay(uint8_t* buffer, size_t size); // 시간, 랩 정보만
    uint8_t* processRecStatus(uint8_t* buffer, size_t size);   // REC 텍스트만
    
    // 타이머 관련
    void setRaceElapsedtime(long time);
    void incrementRaceElapsedTime();
    void clearElapsedTime();
    
    // 레이스 정보 설정
    void setRaceLapInfo(int round, int totalLaps, int lapsCount);
    void setRaceLapInfo(const std::string& text);
    void clearRaceLapInfo();
    
    // 랩 타임 설정
    void setRaceLapTime(const std::string& lapTime);
    void clearRaceLapTime();
    
    // 200m 타임 설정
    void setLast200mTime(const std::string& last200mTime);
    void clearLast200mTime();
    void setRecording(bool recording) {
        _isRecording = recording;
    }
private:
    void setRaceLapInfoInternal();
    std::string formatTime(long time);
    std::string getCurrentDate();
    
    AppSettings _appSettings;
    
    TextOverlayInfo _raceInfo;
    TextOverlayInfo _lapTimeInfo;
    TextOverlayInfo _finishTimeInfo;
    
    std::string _raceDate;
    std::string _raceLapInfoText;
    long _raceElapsedTime{0};
    
    MultiPointTextToUYVY _textRenderer;
    int _cameraTextId = 0;
    int _elapsedTimeTextId = 0;
    int _lapTimeTextId = 0;
    int _last200mTextId = 0;
    int _recordingTextId = 0;
    bool _isRecording = false;
};

#endif // TEXT_OVERLAY_PROCESSOR_H
