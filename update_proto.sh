# 프로젝트 루트 경로(/home/bsoh/dev/EncodeWorker)에서 실행하세요

# 1. 프로토콜 버퍼 소스(.pb.cc, .pb.h) 재생성
protoc -I=src --cpp_out=src src/velodrome.proto

# 2. gRPC 소스(.grpc.pb.cc, .grpc.pb.h) 재생성 (서비스 정의도 있으므로 필요함)
protoc -I=src --grpc_out=src --plugin=protoc-gen-grpc=`which grpc_cpp_plugin` src/velodrome.proto
