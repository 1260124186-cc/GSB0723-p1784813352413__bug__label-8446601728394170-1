# 中医病历重复片段检测系统

## 1 How to Run

### 方式1：本地运行（直接编译）

**依赖要求**：标准C++编译器（g++ 或 clang++，支持C++11）

```bash
# 进入后端目录
cd backend

# 编译
make all

# 运行检测（病历文件放置在 backend/records/ 目录）
./tcm_detector ./records

# 指定输出文件
./tcm_detector ./records -o report.txt

# 输出JSON格式
./tcm_detector ./records -j -o report.json
```

### 方式2：工程化运行（Docker Compose）

**依赖要求**：Docker、Docker Compose

```bash
# 启动所有服务（根目录执行）
docker-compose up --build -d

# 查看容器状态
docker-compose ps

# 进入后端容器执行检测
docker exec -it tcm-backend ./tcm_detector /app/records

# 停止所有服务
docker-compose down
```

## 2 Services

| 服务 | 说明 | 端口 |
|------|------|------|
| backend | 中医病历重复检测核心服务，C++实现Rabin-Karp算法 | 无对外端口 |
| frontend-admin | 管理后台，检测任务管理/报告查看 | 8081 |
| frontend-user | 用户端，病历上传/查重报告查看 | 8082 |

## 3 测试

### 测试1：核心检测功能验证

```bash
# 本地编译运行
cd backend
make all
./tcm_detector ./records

# 预期输出：包含病历ID、总字符数、重复率、重复片段详情的查重报告
# 示例病历 record_001.txt 和 record_002.txt 存在相同的"主诉"内容，应检测出重复
```

### 测试2：工程化部署验证

```bash
# 构建并启动所有服务
docker-compose up --build -d

# 检查容器状态（应显示3个容器均为running）
docker-compose ps

# 验证前端访问
# 管理后台：http://localhost:8081
# 用户端：http://localhost:8082

# 验证后端检测功能
docker exec -it tcm-backend ./tcm_detector /app/records -o /app/output/report.txt

# 查看生成的报告
cat output/report.txt
```

---

## 技术栈

- **后端**：C++11，Rabin-Karp滚动哈希算法，标准库实现
- **前端**：Vue 3 + Vite
- **部署**：Docker + Docker Compose，支持ARM/X86跨平台

## 核心功能

1. **滚动哈希计算**：100字符固定窗口，O(n)时间复杂度
2. **重复检测**：哈希表快速匹配 + 精确比对排除碰撞
3. **报告生成**：包含重复位置、重复率、来源病历ID
