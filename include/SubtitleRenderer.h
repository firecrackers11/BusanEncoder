#ifndef SUBTITLE_RENDERER_H
#define SUBTITLE_RENDERER_H

#include "Frame.h"
#include <string>

class SubtitleRenderer {
public:
    SubtitleRenderer();
    ~SubtitleRenderer();
    
    bool initialize();
    void renderSubtitle(Frame* frame, int frameNumber, int64_t timestamp);
    
private:
    std::string formatTime(int frameNumber, int fps);
    void drawText(Frame* frame, const std::string& text, int x, int y);
};

#endif // SUBTITLE_RENDERER_H
