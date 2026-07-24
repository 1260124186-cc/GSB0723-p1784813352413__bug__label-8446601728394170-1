cmake_minimum_required(VERSION 3.10)
project(tcm_duplicate_detector VERSION 1.0.0 LANGUAGES CXX)

# C++11标准
set(CMAKE_CXX_STANDARD 11)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# 编译选项
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    add_compile_options(-Wall -Wextra -O2)
endif()

# 头文件目录
include_directories(${CMAKE_SOURCE_DIR}/include)

# 源文件
set(SOURCES
    src/main.cpp
    src/record_parser.cpp
    src/hash_calculator.cpp
    src/duplicate_detector.cpp
    src/report_generator.cpp
    src/logger.cpp
)

# 可执行文件
add_executable(tcm_detector ${SOURCES})

# 安装规则
install(TARGETS tcm_detector DESTINATION bin)
