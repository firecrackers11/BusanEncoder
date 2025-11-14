cmake_minimum_required(VERSION 3.10)
project(EncodeWorker)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# 소스 파일
set(SOURCES
    src/main.cpp
    src/FrameBuffer.cpp
    src/UVCCapture.cpp
    src/SubtitleRenderer.cpp
    src/H264Encoder.cpp
    src/NDISender.cpp
    src/EncodeWorker.cpp
)

link_directories(/home/msi/dev/sdk/ndi-sdk/lib/x86_64-linux-gnu)
# 실행 파일 생성
add_executable(EncodeWorker ${SOURCES})

# 인클루드 디렉토리
target_include_directories(EncodeWorker PUBLIC
        ${PROJECT_SOURCE_DIR}/include
        /home/msi/dev/sdk/ndi-sdk/include
)



# 스레드 라이브러리 링크
find_package(Threads REQUIRED)
target_link_libraries(EncodeWorker PUBLIC Threads::Threads ndi)

# TODO: 추가 라이브러리 링크
# - V4L2 (UVC 캡처용)
# - FreeType (자막 렌더링용)
# - NDI SDK (NDI 송출용)
# 예: target_link_libraries(encode_worker ndi freetype)
