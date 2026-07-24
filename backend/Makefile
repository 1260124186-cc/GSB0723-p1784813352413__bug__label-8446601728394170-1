# 中医病历重复片段检测系统 Makefile

CXX = g++
CXXFLAGS = -std=c++11 -Wall -Wextra -O2 -I./include
LDFLAGS =

# 目录
SRC_DIR = src
INC_DIR = include
BUILD_DIR = build

# 源文件和目标文件
SOURCES = $(wildcard $(SRC_DIR)/*.cpp)
OBJECTS = $(patsubst $(SRC_DIR)/%.cpp,$(BUILD_DIR)/%.o,$(SOURCES))
TARGET = tcm_detector

# 默认目标
all: $(BUILD_DIR) $(TARGET)

# 创建构建目录
$(BUILD_DIR):
	mkdir -p $(BUILD_DIR)

# 链接
$(TARGET): $(OBJECTS)
	$(CXX) $(OBJECTS) -o $@ $(LDFLAGS)
	@echo "构建完成: $(TARGET)"

# 编译
$(BUILD_DIR)/%.o: $(SRC_DIR)/%.cpp
	$(CXX) $(CXXFLAGS) -c $< -o $@

# 清理
clean:
	rm -rf $(BUILD_DIR) $(TARGET)
	@echo "清理完成"

# 运行测试
test: $(TARGET)
	./$(TARGET) ./records

# 帮助
help:
	@echo "可用目标:"
	@echo "  all    - 构建项目（默认）"
	@echo "  clean  - 清理构建产物"
	@echo "  test   - 运行测试"
	@echo "  help   - 显示帮助"

.PHONY: all clean test help
