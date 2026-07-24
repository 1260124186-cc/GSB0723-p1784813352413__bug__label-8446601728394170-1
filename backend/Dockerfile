# 中医病历重复片段检测系统 - 后端Dockerfile
# 支持ARM64和AMD64跨平台构建

FROM --platform=$TARGETPLATFORM gcc:12-bookworm AS builder

WORKDIR /app

# 复制源代码
COPY include/ ./include/
COPY src/ ./src/
COPY Makefile ./

# 编译
RUN make all

# 运行阶段 - 使用轻量级镜像
FROM --platform=$TARGETPLATFORM debian:bookworm-slim

WORKDIR /app

# 复制可执行文件
COPY --from=builder /app/tcm_detector ./

# 创建病历目录
RUN mkdir -p /app/records /app/output

# 设置环境变量
ENV LANG=C.UTF-8
ENV LC_ALL=C.UTF-8

# 保持容器运行，通过 docker exec 执行检测
CMD ["tail", "-f", "/dev/null"]
