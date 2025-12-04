#ifndef TEXT_OVERLAY_INFO_H
#define TEXT_OVERLAY_INFO_H

#include <string>
#include "include/core/SkFont.h"
#include "include/core/SkTypeface.h"
#include "include/core/SkFontStyle.h"
#include "include/core/SkFontMgr.h"
#include "include/ports/SkFontMgr_fontconfig.h"
#include "include/ports/SkFontScanner_FreeType.h"

enum class TextAlign {
    Left,
    Center,
    Right
};

struct TextOverlayInfo {
    std::string text;
    int x = 0;
    int y = 0;
    int fontSize = 70;
    std::string fontColor = "White";
    TextAlign textAlignment = TextAlign::Left;
    
    // Font 설정
    std::string fontFamily = "Courier";
    int fontWeight = static_cast<int>(SkFontStyle::kBold_Weight);
    int fontWidth = static_cast<int>(SkFontStyle::kNormal_Width);
    SkFontStyle::Slant fontSlant = SkFontStyle::kUpright_Slant;
    
    // SKFont 생성
    SkFont getFont() const {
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
        
        SkFont font(typeface, static_cast<SkScalar>(fontSize));
        return font;
    }
};

#endif // TEXT_OVERLAY_INFO_H
