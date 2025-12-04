#ifndef CONFIG_LOADER_H
#define CONFIG_LOADER_H

#include <string>
#include <iostream>
#include <toml.hpp>
#include "TextOverlayProcessor.h"
#include "TextOverlayInfo.h"

class ConfigLoader {
public:
    static AppSettings loadAppSettings(const std::string& configPath) {
        AppSettings settings;
        
        try {
            auto config = toml::parse_file(configPath);
            
            if (auto appConfig = config["AppSettings"].as_table()) {
                settings.frameRate = appConfig->get("FrameRate")->value_or(50.0);
                settings.cameraAlias = appConfig->get("CameraAlias")->value_or("CAM1");
                settings.width = appConfig->get("Width")->value_or(1920);
                settings.height = appConfig->get("Height")->value_or(1080);
                settings.recordingRoot = appConfig->get("RecordingRoot")->value_or("/mnt/recording_data");

            }
        } catch (const toml::parse_error& e) {
            std::cerr << "TOML parse error: " << e.description() << std::endl;
            std::cerr << "  at line " << e.source().begin.line << std::endl;
        } catch (const std::exception& e) {
            std::cerr << "Error loading config: " << e.what() << std::endl;
        }

        return settings;
    }
    
    static TextOverlayInfo loadTextOverlayInfo(const std::string& configPath, const std::string& section) {
        TextOverlayInfo info;
        
        try {
            auto config = toml::parse_file(configPath);
            
            if (auto textConfig = config[section].as_table()) {
                info.text = textConfig->get("Text")->value_or("");
                info.x = textConfig->get("X")->value_or(0);
                info.y = textConfig->get("Y")->value_or(0);
                info.fontSize = textConfig->get("FontSize")->value_or(70);
                info.fontColor = textConfig->get("FontColor")->value_or("White");
                info.fontFamily = textConfig->get("FontFamily")->value_or("Courier");
                info.fontWeight = textConfig->get("FontWeight")->value_or(700);
            }
        } catch (const toml::parse_error& e) {
            std::cerr << "TOML parse error: " << e.description() << std::endl;
        } catch (const std::exception& e) {
            std::cerr << "Error loading text overlay config: " << e.what() << std::endl;
        }
        
        return info;
    }
};

#endif // CONFIG_LOADER_H
