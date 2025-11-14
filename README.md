# EncodeWorker - 영상 캡처/처리/송출 시스템

## 개요
UVC 카메라 입력을 받아 자막 처리 후 H.264 인코딩(파일 저장)과 NDI 송출을 동시에 수행하는 시스템

## 프로젝트 구조

```
.
├── include/                    # 헤더 파일
│   ├── Frame.h                 # 프레임/커맨드 구조체
│   ├── FrameBuffer.h           # 스레드 간 버퍼 클래스
│   ├── UVCCapture.h            # UVC 카메라 캡처
│   ├── SubtitleRenderer.h      # 자막 렌더링
│   ├── H264Encoder.h           # H.264 인코딩 (FFmpeg)
│   ├── NDISender.h             # NDI 송출
│   └── EncodeWorker.h          # 메인 워커 (전체 조율)
├── src/                        # 구현 파일
│   ├── FrameBuffer.cpp
│   ├── UVCCapture.cpp
│   ├── SubtitleRenderer.cpp
│   ├── H264Encoder.cpp
│   ├── NDISender.cpp
│   ├── EncodeWorker.cpp
│   └── main.cpp
└── CMakeLists.txt              # 빌드 설정
```

## 데이터 흐름

```
[UVC Camera]
    ↓ captureLoop
[captureBuffer]
    ↓ processLoop (자막 처리)
    ├→ [ndiBuffer] → ndiLoop → [NDI 송출] (항상 동작)
    └→ [encodeBuffer] → encodeLoop → [H.264 파일] (녹화 중에만)
```

## 스레드 구조

1. **captureThread**: UVC 카메라에서 프레임 캡처
2. **processThread**: 자막 합성 및 버퍼 분배
3. **ndiThread**: NDI 네트워크 송출 (항상 동작)
4. **encodeThread**: 파일 인코딩 (녹화 중에만 동작)
5. **commandThread**: 외부 명령 처리

## 명령어

- `start_game`: 경기 시작 (프레임 카운트 시작, 자막 생성)
- `stop_game`: 경기 종료
- `start_rec`: 녹화 시작 (파일 저장 시작)
- `stop_rec`: 녹화 중지
- `quit`: 프로그램 종료

## 빌드 방법

```bash
mkdir build
cd build
cmake ..
make
```

## 실행

```bash
./encode_worker
```

## TODO - 구현 필요 사항

### UVCCapture.cpp
- V4L2 API를 사용한 UVC 카메라 초기화
- 버퍼 매핑 및 프레임 캡처
- 실제 타임스탬프 처리

### SubtitleRenderer.cpp
- FreeType을 사용한 폰트 렌더링
- 프레임 버퍼에 텍스트 오버레이
- 타임코드 포맷팅 및 위치 지정

### H264Encoder.cpp
- FFmpeg popen 대신 libavcodec 직접 사용 고려
- QSV 하드웨어 가속 설정
- 에러 처리 강화

### NDISender.cpp
- NDI SDK 초기화
- NDI 프레임 송출 구현
- 네트워크 에러 처리

## 의존성

- **V4L2**: UVC 카메라 제어 (리눅스 커널 포함)
- **FFmpeg**: H.264 인코딩 (시스템 설치 필요)
- **FreeType**: 자막 텍스트 렌더링 (옵션)
- **NDI SDK**: NDI 송출 (별도 다운로드)
- **pthread**: 멀티스레딩

## 설치 (Ubuntu)

```bash
# 기본 도구
sudo apt install build-essential cmake

# FFmpeg
sudo apt install ffmpeg

# FreeType (자막용)
sudo apt install libfreetype6-dev

# V4L2 개발 라이브러리
sudo apt install libv4l-dev

# NDI SDK는 NewTek 홈페이지에서 다운로드
```

## 성능 최적화

- 메모리 복사 방식 사용 (단순성)
- 각 스레드는 독립적으로 동작
- NDI 송출은 인코딩 영향 없이 항상 동작
- QSV 하드웨어 인코딩으로 CPU 부하 최소화

## 주의사항

- Intel N100 환경 최적화 (1채널, 우분투 CLI)
- 메모리 복사 오버헤드는 실전 테스트 결과 무시 가능
- 6개월 검증된 구조를 C++로 포팅
