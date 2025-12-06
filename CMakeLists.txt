cmake_minimum_required(VERSION 3.15) # 3.10보다는 최신 버전 권장 (gRPC 호환성 위해)
project(EncodeWorker)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# -------------------------------------------------------
# 0. 의존성 패키지 찾기 (순서가 중요합니다!)
# -------------------------------------------------------
# 사용자가 빌드한 라이브러리 경로 (.local) 지정
list(APPEND CMAKE_PREFIX_PATH "$ENV{HOME}/.local")

# gRPC 및 의존성 라이브러리 (순서 중요)
find_package(absl CONFIG REQUIRED)
find_package(Protobuf CONFIG REQUIRED)
find_package(gRPC CONFIG REQUIRED)
find_package(fmt REQUIRED)
find_package(spdlog REQUIRED)

# 생성된 pb 소스들
set(PROTO_SRCS
        velodrome.pb.cc
        velodrome.grpc.pb.cc
)

set(PROTO_HDRS
        velodrome.pb.h
        velodrome.grpc.pb.h
)

# -------------------------------------------------------
# 1. 경로 변수 설정 (유지보수를 위해 변수로 관리)
# -------------------------------------------------------
set(SKIA_DIR "${PROJECT_SOURCE_DIR}/vendor/skia")
# [수정 후] 사용자 홈 디렉토리(/home/bsoh)를 자동으로 가져옵니다.
set(NDI_SDK_DIR "$ENV{HOME}/dev/sdk/ndi-sdk")

set(PROTO_SRCS
        src/velodrome.pb.cc
        src/velodrome.grpc.pb.cc
)

set(PROTO_HDRS
        src/velodrome.pb.h
        src/velodrome.grpc.pb.h
)

# -------------------------------------------------------
# 2. 소스 파일 지정
# -------------------------------------------------------
set(SOURCES
        src/main.cpp
        src/FrameBuffer.cpp
        src/UVCCapture.cpp
        src/SubtitleRenderer.cpp
        src/H264Encoder.cpp
        src/NDISender.cpp
        src/EncodeWorker.cpp
        src/MultiPointTextToUYVY.cpp
        src/TextOverlayProcessor.cpp
        include/EncoderGrpcClient.h
        src/EncoderGrpcClient.cpp
        include/FramePool.h
        src/FramePool.cpp
)

# -------------------------------------------------------
# 3. 라이브러리 검색 경로 추가
# -------------------------------------------------------
# NDI 라이브러리가 있는 경로를 링커에게 알려줍니다.
link_directories(${NDI_SDK_DIR}/lib/x86_64-linux-gnu)

# -------------------------------------------------------
# 4. 실행 파일 생성
# -------------------------------------------------------
add_executable(EncodeWorker
        ${SOURCES}
        ${PROTO_SRCS}
        ${PROTO_HDRS}
)

# -------------------------------------------------------
# 5. 인클루드 디렉토리 (헤더 파일 경로)
# -------------------------------------------------------
target_include_directories(EncodeWorker PUBLIC
        ${PROJECT_SOURCE_DIR}/include
        ${NDI_SDK_DIR}/include
        ${SKIA_DIR}  # [수정] 오타 '}' 제거 및 변수 사용
        ${PROJECT_SOURCE_DIR}/src      # velodrome.pb.h가 src에 있으니 필요
)

# -------------------------------------------------------
# 6. 라이브러리 링크 (여기가 가장 중요합니다)
# -------------------------------------------------------
find_package(Threads REQUIRED)

target_link_libraries(EncodeWorker PUBLIC
        # (1) 스레드
        Threads::Threads

        # (2) NDI (libndi.so 파일을 찾아서 링크)
        ndi

        # (3) Skia 및 필수 의존성
        ${SKIA_DIR}/lib/libskia.a  # Skia 정적 라이브러리 직접 지정
        GL          # OpenGL (Skia 필수)
        dl          # Dynamic Loading (Skia 필수)
        z           # Compression (Skia 필수)
        fontconfig  # 폰트 설정 (Skia 필수)
        freetype    # 폰트 렌더링 (Skia/자막 필수)

        # (4) 기타 시스템 라이브러리
        # V4L2는 보통 시스템 호출(ioctl)을 사용하므로 별도 라이브러리 링크가
        # 필요 없는 경우가 많으나, libv4l2를 쓴다면 아래 주석 해제
        # v4l2

        gRPC::grpc++                   # ★ 이게 핵심
        protobuf::libprotobuf          # (상황에 따라 필요)
        fmt::fmt-header-only
        spdlog::spdlog_header_only
)