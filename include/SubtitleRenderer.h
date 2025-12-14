#ifndef SUBTITLE_RENDERER_H
#define SUBTITLE_RENDERER_H

#include "Frame.h"
#include "TextOverlayProcessor.h"
#include <string>
#include "MultiPointTextToUYVY.h"

class SubtitleRenderer {
public:
    SubtitleRenderer();
    ~SubtitleRenderer();
    
    bool initialize(const AppSettings& settings);
    void renderSubtitle(Frame* frame, long frameNumber, int64_t timestamp);
    void renderRecStatus(uint8_t* data);

    void updateRoundInfo(const std::string& roundInfo);
    void updateLapText(const std::string& lapInfo);
    void triggerLast200m(const std::string& recordTime);
    void triggerLapTime(const std::string& lapTime);

    // [New] 초기화 (이전 답변 연장)
    void reset(const std::string& roundInfo);
    void startGame();

private:
    std::string formatTime(long frameNumber, int fps);
    void drawText(Frame* frame, const std::string& text, int x, int y);

    std::optional<TextOverlayProcessor> _processor;
    size_t _bufferSize = 0;

    std::mutex dataMutex; // 데이터 보호용 뮤텍스

    // 상태 변수들
    std::string currentLapText = "";        // 예: "1/5"

    // 자막 상태 변수들
    std::string roundInfo;
    bool isRacing = false;
    bool showLapInfo = true;
    bool showLapTime = false;
    bool showLast200m = false;
    std::chrono::steady_clock::time_point lastLapTimeStartTime;
    std::string last200mText = "";
    std::string lapTime = "";

    std::unique_ptr<MultiPointTextToUYVY> _textRenderer;
};

#endif // SUBTITLE_RENDERER_H
