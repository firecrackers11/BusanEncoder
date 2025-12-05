#!/bin/bash

# --- 설정 변수 ---
TARGET_HOSTS=("192.168.0.101" "192.168.0.102" "192.168.0.103" "192.168.0.104")
TARGET_USER="speed"
TARGET_BASE_DIR="/mnt/encoder/pgm" 
SERVICE_NAME="encodeworker.service" # 서비스 이름 변수 처리

# 배포할 소스 파일
SOURCE_EXECUTABLE="./cmake-build-release/EncodeWorker"
SOURCE_CONFIG="./config.ini" 

# --- 함수 정의 ---
deploy_to_host() {
    local host=$1
    local target_path="${TARGET_BASE_DIR}/"

    echo "============================================="
    echo "🎯 [${host}] 배포 프로세스 시작"
    echo "============================================="

    # 1. 서비스 중지 (sudo 권한 필요)
    echo "  - 🛑 서비스 중지 중... (${SERVICE_NAME})"
    # -t 옵션: sudo 비밀번호 입력을 위한 터미널 할당 불가시 생략 가능하나, 
    # 비밀번호 없이 sudo를 쓰려면 sudoers 설정이 필요합니다.
    ssh ${TARGET_USER}@${host} "sudo -n systemctl stop ${SERVICE_NAME}"

    # 2. 폴더 생성 및 파일 전송
    echo "  - 📂 배포 디렉토리 확인 및 파일 전송..."
    ssh ${TARGET_USER}@${host} "mkdir -p ${target_path}"
    
    if [ -f "${SOURCE_EXECUTABLE}" ]; then
        rsync -avz "${SOURCE_EXECUTABLE}" "${TARGET_USER}@${host}:${target_path}"
    else
        echo "❌ 오류: 실행 파일이 없습니다."
        return 1
    fi
    
    if [ -f "${SOURCE_CONFIG}" ] && [[ "${SOURCE_CONFIG}" != "./config.ini" ]]; then
        rsync -avz "${SOURCE_CONFIG}" "${TARGET_USER}@${host}:${target_path}"
    fi

    # 3. 서비스 재시작
    echo "  - 🚀 서비스 재시작 중... (${SERVICE_NAME})"
    ssh ${TARGET_USER}@${host} "sudo -n systemctl restart ${SERVICE_NAME}"

    if [ $? -eq 0 ]; then
        echo "✅ [${host}] 모든 작업 완료!"
    else
        echo "❌ [${host}] 서비스 재시작 실패. 상태를 확인하세요."
    fi
}

# --- 메인 실행 ---
echo "--- 인코더 프로젝트 자동 배포 및 재시작 ---"

for host in "${TARGET_HOSTS[@]}"; do
    deploy_to_host "${host}"
done

echo "--- 전체 배포 완료 ---"