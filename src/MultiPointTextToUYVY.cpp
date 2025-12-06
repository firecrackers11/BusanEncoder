#include "MultiPointTextToUYVY.h"
#include <iostream>
#include <cstring>
#include <algorithm>
#include "include/core/SkSurface.h"
#include "include/core/SkCanvas.h"
#include "include/core/SkRect.h"
#include "include/core/SkTypeface.h"
#include "include/core/SkFontMgr.h"
#include "include/ports/SkFontMgr_fontconfig.h"
#include "include/ports/SkFontScanner_FreeType.h"

MultiPointTextToUYVY::MultiPointTextToUYVY(int width, int height, float textSize)
    : _width(width), _height(height), _uyvyBufferPtr(nullptr), _uyvyBufferSize(0)
{
    // 폰트 설정
    std::string fontFamily = "DejaVu Sans Mono Bold";
    int fontWeight = static_cast<int>(SkFontStyle::kBold_Weight);
    int fontWidth = static_cast<int>(SkFontStyle::kNormal_Width);
    SkFontStyle::Slant fontSlant = SkFontStyle::kUpright_Slant;
    SkFontStyle style(
            static_cast<SkFontStyle::Weight>(fontWeight),
            static_cast<SkFontStyle::Width>(fontWidth),
            fontSlant
        );
    sk_sp<SkFontMgr> fontMgr = SkFontMgr_New_FontConfig(nullptr, SkFontScanner_Make_FreeType());
    sk_sp<SkTypeface> typeface = fontMgr->matchFamilyStyle(fontFamily.c_str(), style);

    if (!typeface) {
        // 폰트를 못 찾으면 기본 폰트 로드 (또는 에러 처리)
        typeface = fontMgr->matchFamilyStyle(nullptr, style);
    }
    
    _font = SkFont(typeface, textSize);
    _font.setEdging(SkFont::Edging::kAntiAlias);
    
    // 텍스트 페인트 설정
    _textPaint.setColor(SK_ColorWHITE);
    _textPaint.setAntiAlias(true);
    
    // 외곽선 페인트 설정
    _outlinePaint.setColor(SK_ColorBLACK);
    _outlinePaint.setAntiAlias(true);
    _outlinePaint.setStyle(SkPaint::kStroke_Style);
    _outlinePaint.setStrokeWidth(_strokeWidth);
}

MultiPointTextToUYVY::~MultiPointTextToUYVY() {
}

int MultiPointTextToUYVY::addText(const std::string& text, int x, int y, 
                                   SkColor textColor, SkColor outlineColor) {
    TextInfo textInfo;
    textInfo.currentText = text;
    textInfo.positionX = x;
    textInfo.positionY = y;
    textInfo.textColor = textColor;
    textInfo.outlineColor = outlineColor;
    textInfo.isVisible = true;
    
    initializeTextBitmap(textInfo);
    _textInfos.push_back(std::move(textInfo));
    
    return static_cast<int>(_textInfos.size()) - 1;
}

void MultiPointTextToUYVY::initializeTextBitmap(TextInfo& textInfo) {
    // 텍스트 경계 계산
    SkRect bounds;
    
    SkPaint measurePaint;
    measurePaint.setStyle(SkPaint::kStroke_Style);
    measurePaint.setStrokeWidth(_strokeWidth);
    
    _font.measureText(textInfo.currentText.c_str(), textInfo.currentText.length(), 
                      SkTextEncoding::kUTF8, &bounds, &measurePaint);
    
    textInfo.textWidth = static_cast<int>(std::ceil(bounds.width())) + 50;
    textInfo.textHeight = static_cast<int>(std::ceil(bounds.height())) + 20;
    
    if (textInfo.textWidth <= 0) textInfo.textWidth = 1;
    if (textInfo.textHeight <= 0) textInfo.textHeight = 1;
    
    // 이미지 버퍼 생성
    textInfo.imageInfo = SkImageInfo::Make(
        textInfo.textWidth, textInfo.textHeight,
        kRGBA_8888_SkColorType, kPremul_SkAlphaType
    );
    
    textInfo.rgbaData.resize(textInfo.imageInfo.computeMinByteSize());
    
    updateTextBitmap(textInfo);
}

void MultiPointTextToUYVY::updateTextBitmap(TextInfo& textInfo) {
    // 서피스 생성
    sk_sp<SkSurface> surface = SkSurfaces::WrapPixels(
        textInfo.imageInfo,
        textInfo.rgbaData.data(),
        textInfo.imageInfo.minRowBytes()
    );
    
    if (!surface) {
        std::cerr << "FATAL: SkSurface creation failed" << std::endl;
        return;
    }
    
    SkCanvas* canvas = surface->getCanvas();
    canvas->clear(SK_ColorTRANSPARENT);
    
    // 텍스트 경계 계산
    SkRect bounds;
    _font.measureText(textInfo.currentText.c_str(), textInfo.currentText.length(),
                      SkTextEncoding::kUTF8, &bounds);
    
    // 페인트 설정
    SkPaint textPaint;
    textPaint.setColor(textInfo.textColor);
    textPaint.setAntiAlias(true);

    SkPaint outlinePaint;
    outlinePaint.setColor(textInfo.outlineColor);
    outlinePaint.setAntiAlias(true);
    outlinePaint.setStyle(SkPaint::kStroke_Style);
    outlinePaint.setStrokeWidth(_strokeWidth);
    
    // 텍스트 그리기 (외곽선 먼저, 그 다음 텍스트)
    float marginTop = 10.0f;
    float drawY = -bounds.fTop + marginTop;

    // 가로(X) 방향도 외곽선 때문에 왼쪽이 잘릴 수 있으므로 살짝 띄워주는 것이 좋습니다.
    float marginLeft = 5.0f;

    canvas->drawString(textInfo.currentText.c_str(), 0, drawY, _font, outlinePaint);
    canvas->drawString(textInfo.currentText.c_str(), 0, drawY, _font, textPaint);
    
    textInfo.needsUpdate = false;
}

void MultiPointTextToUYVY::updateText(int index, const std::string& newText) {
    if (index < 0 || index >= static_cast<int>(_textInfos.size())) {
        std::cerr << "Index out of range: " << index << std::endl;
        return;
    }
    
    TextInfo& textInfo = _textInfos[index];
    if (textInfo.currentText != newText) {
        textInfo.currentText = newText;
        textInfo.needsUpdate = true;
        textInfo.isVisible = !newText.empty();
        
        // 텍스트가 변경되면 비트맵 크기를 다시 계산
        initializeTextBitmap(textInfo);
    }
}

void MultiPointTextToUYVY::updateAllTexts(const std::vector<std::string>& newTexts) {
    if (newTexts.size() != _textInfos.size()) {
        std::cerr << "Number of texts must match the number of items" << std::endl;
        return;
    }
    
    for (size_t i = 0; i < newTexts.size(); i++) {
        updateText(static_cast<int>(i), newTexts[i]);
    }
}

void MultiPointTextToUYVY::setTextPosition(int index, int x, int y) {
    if (index < 0 || index >= static_cast<int>(_textInfos.size())) {
        std::cerr << "Index out of range: " << index << std::endl;
        return;
    }
    
    _textInfos[index].positionX = x;
    _textInfos[index].positionY = y;
}

void MultiPointTextToUYVY::setTextColor(int index, SkColor textColor, SkColor outlineColor) {
    if (index < 0 || index >= static_cast<int>(_textInfos.size())) {
        std::cerr << "Index out of range: " << index << std::endl;
        return;
    }
    
    TextInfo& textInfo = _textInfos[index];
    textInfo.textColor = textColor;
    textInfo.outlineColor = outlineColor;
    textInfo.needsUpdate = true;
    updateTextBitmap(textInfo);
}

void MultiPointTextToUYVY::setTextVisibility(int index, bool isVisible) {
    if (index < 0 || index >= static_cast<int>(_textInfos.size())) {
        std::cerr << "Index out of range: " << index << std::endl;
        return;
    }
    
    _textInfos[index].isVisible = isVisible;
}

void MultiPointTextToUYVY::setAllTextVisibility(bool isVisible) {
    for (auto& textInfo : _textInfos) {
        textInfo.isVisible = isVisible;
    }
}

void MultiPointTextToUYVY::removeText(int index) {
    if (index < 0 || index >= static_cast<int>(_textInfos.size())) {
        std::cerr << "Index out of range: " << index << std::endl;
        return;
    }
    
    _textInfos.erase(_textInfos.begin() + index);
}

void MultiPointTextToUYVY::clearAllTexts() {
    _textInfos.clear();
}

void MultiPointTextToUYVY::applyTextToUYVY(uint8_t* originalUYVY, size_t size) {
    // 원본 버퍼 포인터 저장 (직접 수정)
    _uyvyBufferPtr = originalUYVY;
    _uyvyBufferSize = size;

    // 각 텍스트에 대해 처리
    for (auto& textInfo : _textInfos) {
        if (!textInfo.isVisible) {
            continue;
        }
        
        if (textInfo.needsUpdate) {
            updateTextBitmap(textInfo);
        }
        
        applyTextInfoToUYVY(textInfo);
    }
}

void MultiPointTextToUYVY::applyTextInfoToUYVY(const TextInfo& textInfo) {
    int x = textInfo.positionX;
    int y = textInfo.positionY;
    
    // 경계 확인
    if (x < 0) x = 0;
    if (y < 0) y = 0;
    if (x + textInfo.textWidth > _width) x = _width - textInfo.textWidth;
    if (y + textInfo.textHeight > _height) y = _height - textInfo.textHeight;
    
    const uint8_t* rgbaPtr = textInfo.rgbaData.data();
    
    for (int ty = 0; ty < textInfo.textHeight; ty++) {
        for (int tx = 0; tx < textInfo.textWidth; tx++) {
            int srcOffset = (ty * textInfo.textWidth + tx) * 4;
            uint8_t red = rgbaPtr[srcOffset];
            uint8_t green = rgbaPtr[srcOffset + 1];
            uint8_t blue = rgbaPtr[srcOffset + 2];
            uint8_t alpha = rgbaPtr[srcOffset + 3];
            
            if (alpha == 0) {
                continue;
            }
            
            applyPixelToUYVY(x + tx, y + ty, red, green, blue);
        }
    }
}

void MultiPointTextToUYVY::applyPixelToUYVY(int x, int y, uint8_t red, uint8_t green, uint8_t blue) {
    // 화면 경계 확인
    if (x < 0 || x >= _width || y < 0 || y >= _height) {
        return;
    }
    
    // RGB를 YUV로 변환
    uint8_t Y = static_cast<uint8_t>(0.299 * red + 0.587 * green + 0.114 * blue);
    uint8_t U = static_cast<uint8_t>(-0.169 * red - 0.331 * green + 0.5 * blue + 128);
    uint8_t V = static_cast<uint8_t>(0.5 * red - 0.419 * green - 0.081 * blue + 128);
    
    // UYVY 포맷에서 픽셀 위치 계산
    // UYVY는 4바이트로 2픽셀을 인코딩 (U, Y1, V, Y2)
    int pixelPairIndex = y * _width + (x & ~1);
    int bufferIndex = pixelPairIndex * 2;
    
    // 버퍼 범위 검사
    if (bufferIndex + 3 >= static_cast<int>(_uyvyBufferSize)) {
        return;
    }
    
    if ((x % 2) == 0) { // 짝수 픽셀
        _uyvyBufferPtr[bufferIndex] = U;
        _uyvyBufferPtr[bufferIndex + 1] = Y;
    } else { // 홀수 픽셀
        _uyvyBufferPtr[bufferIndex + 2] = V;
        _uyvyBufferPtr[bufferIndex + 3] = Y;
    }
}
