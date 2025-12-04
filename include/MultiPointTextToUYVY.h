#ifndef MULTI_POINT_TEXT_TO_UYVY_H
#define MULTI_POINT_TEXT_TO_UYVY_H

#include <vector>
#include <string>
#include <cstdint>
#include "include/core/SkFont.h"
#include "include/core/SkPaint.h"
#include "include/core/SkColor.h"
#include "include/core/SkImageInfo.h"

class MultiPointTextToUYVY {
public:
    MultiPointTextToUYVY(int width = 1920, int height = 1080, float textSize = 70.0f);
    ~MultiPointTextToUYVY();
    
    // 텍스트 관리
    int addText(const std::string& text, int x, int y, 
                SkColor textColor = SK_ColorWHITE, 
                SkColor outlineColor = SK_ColorBLACK);
    void updateText(int index, const std::string& newText);
    void updateAllTexts(const std::vector<std::string>& newTexts);
    void setTextPosition(int index, int x, int y);
    void setTextColor(int index, SkColor textColor, SkColor outlineColor = SK_ColorBLACK);
    void setTextVisibility(int index, bool isVisible);
    void setAllTextVisibility(bool isVisible);
    void removeText(int index);
    void clearAllTexts();
    
    // UYVY 처리 (원본 버퍼 직접 수정)
    void applyTextToUYVY(uint8_t* originalUYVY, size_t size);
    
private:
    struct TextInfo {
        std::string currentText;
        std::vector<uint8_t> rgbaData;
        SkImageInfo imageInfo;
        int textWidth = 0;
        int textHeight = 0;
        int positionX = 0;
        int positionY = 0;
        bool needsUpdate = true;
        bool isVisible = true;
        SkColor textColor = SK_ColorWHITE;
        SkColor outlineColor = SK_ColorBLACK;
    };
    
    void initializeTextBitmap(TextInfo& textInfo);
    void updateTextBitmap(TextInfo& textInfo);
    void applyTextInfoToUYVY(const TextInfo& textInfo);
    void applyPixelToUYVY(int x, int y, uint8_t red, uint8_t green, uint8_t blue);
    
    int _width;
    int _height;
    uint8_t* _uyvyBufferPtr = nullptr;
    size_t _uyvyBufferSize = 0;
    std::vector<TextInfo> _textInfos;
    
    SkFont _font;
    SkPaint _textPaint;
    SkPaint _outlinePaint;
    float _strokeWidth = 5.0f;
};

#endif // MULTI_POINT_TEXT_TO_UYVY_H
