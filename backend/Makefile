# 中医病历重复片段检测系统 Makefile

CXX = g++
CXXFLAGS = -std=c++11 -Wall -Wextra -O2 -I./include
LDFLAGS =

# 目录
SRC_DIR = src
INC_DIR = include
TEST_DIR = tests
BUILD_DIR = build

# 源文件和目标文件
SOURCES = $(wildcard $(SRC_DIR)/*.cpp)
LIB_SOURCES = $(filter-out $(SRC_DIR)/main.cpp,$(SOURCES))
OBJECTS = $(patsubst $(SRC_DIR)/%.cpp,$(BUILD_DIR)/%.o,$(SOURCES))
LIB_OBJECTS = $(patsubst $(SRC_DIR)/%.cpp,$(BUILD_DIR)/%.o,$(LIB_SOURCES))

TARGET = tcm_detector
TEST_TARGET = $(BUILD_DIR)/test_dedup

# 默认目标
all: $(BUILD_DIR) $(TARGET)

# 创建构建目录
$(BUILD_DIR):
	mkdir -p $(BUILD_DIR)

# 链接主程序
$(TARGET): $(OBJECTS)
	$(CXX) $(OBJECTS) -o $@ $(LDFLAGS)
	@echo "构建完成: $(TARGET)"

# 编译 src 下的源文件
$(BUILD_DIR)/%.o: $(SRC_DIR)/%.cpp
	$(CXX) $(CXXFLAGS) -c $< -o $@

# 编译测试文件
$(BUILD_DIR)/test_dedup.o: $(TEST_DIR)/test_dedup.cpp
	$(CXX) $(CXXFLAGS) -c $< -o $@

# 链接单元测试（不含 main.o，由 test_dedup.cpp 提供 main）
$(TEST_TARGET): $(BUILD_DIR)/test_dedup.o $(LIB_OBJECTS)
	$(CXX) $(BUILD_DIR)/test_dedup.o $(LIB_OBJECTS) -o $@ $(LDFLAGS)
	@echo "构建完成: $@"

# 运行单元测试
unit-test: $(BUILD_DIR) $(TEST_TARGET)
	./$(TEST_TARGET)

# 用内置样例病历做一次冒烟运行
smoke: $(TARGET)
	./$(TARGET) ./records

# 用回归样例（前缀ID/多来源）运行
repro: $(TARGET)
	./$(TARGET) ./tests/fixtures -w 20

# CLI 入口校验：窗口脏值、缺参、未知选项等入口错误
test-window: $(TARGET)
	@bash tests/test_cli.sh

# 清理
clean:
	rm -rf $(BUILD_DIR) $(TARGET)
	@echo "清理完成"

# 前后端一致性交叉校验（需 node）
cross-check: $(TARGET)
	@for ws in 1 20 30 100; do \
		node tests/cross_check.js ./records $$ws || exit 1; \
	done
	@for ws in 1 20 100; do \
		node tests/cross_check.js ./tests/fixtures $$ws || exit 1; \
	done

# 一键跑全部校验
test: unit-test test-window cross-check
	@echo "== 全部校验通过 =="

# 帮助
help:
	@echo "可用目标:"
	@echo "  all          - 构建主程序（默认）"
	@echo "  unit-test    - 构建并运行 C++ 单元测试"
	@echo "  test-window  - 窗口参数脏输入校验"
	@echo "  cross-check  - 前后端检测结果一致性交叉校验（需 node）"
	@echo "  test         - 运行全部校验（unit-test + test-window + cross-check）"
	@echo "  smoke        - 在 ./records 样例上冒烟运行"
	@echo "  repro        - 在 tests/fixtures 回归样例上运行"
	@echo "  clean        - 清理构建产物"
	@echo "  help         - 显示帮助"

.PHONY: all clean unit-test test-window cross-check test smoke repro help
