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

### 测试1b：多来源 / 相似编号回归样例（可稳定复现）

`backend/records_repro/` 提供了一组能稳定复现历史缺陷的样例：三份病历共享同一段"主诉"内容，且病历编号存在子串关系（`TCM1` 是 `TCM12` 的子串）。

```bash
cd backend
make all
./tcm_detector ./records_repro -w 50
```

预期（修复后）：每份病历的"重复来源"都应完整、去重且互不串台。

| 病历ID | 重复率 | 重复来源 |
|--------|--------|----------|
| TCM1   | 43.89% | TCM12, TCM99 |
| TCM12  | 56.93% | TCM1, TCM99 |
| TCM99  | 62.16% | TCM1, TCM12 |

历史缺陷表现：`TCM1` 因是 `TCM12` 的子串被误判为"已包含"而丢失，或被拼接成同一来源导致串台。

窗口参数边界校验（非正整数直接报错退出，避免结果失真）：

```bash
./tcm_detector ./records_repro -w 0      # 错误: 窗口大小必须为正整数
./tcm_detector ./records_repro -w abc    # 错误: 无效的窗口大小参数
```

### 测试1c：参数严格失败路径 + 多来源回归样例

`backend/records_regression/` 提供一组更完整的回归样例：`TCM1 ⊂ TCM12 ⊂ TCM123`（编号互为子串）与 `TCM9` 共享同一段主诉正文（多来源重叠），`TCM200` 为无重复对照，`TCM9`/`TCM12` 正文过短用于覆盖长度不足分支。

参数解析为**严格失败路径**：缺参、未知选项、非正整数、超大值都直接报错退出（返回非零），不再静默沿用默认值：

```bash
cd backend && make all
./tcm_detector ./records_regression -w          # 错误: 选项 -w 缺少参数（窗口大小）
./tcm_detector ./records_regression -o          # 错误: 选项 -o 缺少参数（输出文件路径）
./tcm_detector ./records_regression -x          # 错误: 未知选项: -x
./tcm_detector ./records_regression -w 0        # 错误: 窗口大小必须为正整数
./tcm_detector ./records_regression -w abc      # 错误: 无效的窗口大小参数
./tcm_detector ./records_regression -w 99999999999999999999   # 错误: 无效的窗口大小参数（超大值溢出）
```

正常检测（`-w 50`）预期结果，汇总 / JSON / 命令行输出与前端展示完全一致：

| 病历ID | 重复率 | 重复来源（按ID字典序） |
|--------|--------|------------------------|
| TCM1   | 65.34% | TCM12, TCM123, TCM9 |
| TCM12  | 69.28% | TCM1, TCM123, TCM9 |
| TCM123 | 68.45% | TCM1, TCM12, TCM9 |
| TCM9   | 69.28% | TCM1, TCM12, TCM123 |
| TCM200 | 0.00%  | （无重复） |

```bash
./tcm_detector ./records_regression -w 50                        # 命令行汇总
./tcm_detector ./records_regression -w 50 -j                     # JSON，sourceRecordId 字段与汇总来源一致
./tcm_detector ./records_regression -w 50 -o report.txt          # 文件汇总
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
