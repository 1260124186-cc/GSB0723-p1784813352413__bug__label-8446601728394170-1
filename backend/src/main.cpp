/**
 * @file main.cpp
 * @brief 中医病历重复片段检测系统 - 主程序入口
 */
#include "types.h"
#include "record_parser.h"
#include "hash_calculator.h"
#include "duplicate_detector.h"
#include "report_generator.h"
#include "logger.h"
#include <iostream>
#include <fstream>
#include <string>
#include <vector>

using namespace tcm;

void printUsage(const char* programName) {
    std::cout << "\n中医病历重复片段检测系统\n";
    std::cout << "========================================\n";
    std::cout << "用法: " << programName << " <病历目录路径> [选项]\n\n";
    std::cout << "选项:\n";
    std::cout << "  -w <窗口大小>  子串长度，默认100字符\n";
    std::cout << "  -o <输出文件>  保存报告到文件\n";
    std::cout << "  -j             输出JSON格式\n";
    std::cout << "  -v             详细日志模式\n";
    std::cout << "  -h             显示帮助信息\n\n";
    std::cout << "示例:\n";
    std::cout << "  " << programName << " ./records\n";
    std::cout << "  " << programName << " ./records -w 50 -o report.txt\n";
    std::cout << "  " << programName << " ./records -j -o report.json\n";
}

int main(int argc, char* argv[]) {
    // 默认参数
    std::string recordDir = "./records";
    std::string outputFile = "";
    size_t windowSize = 100;
    bool jsonOutput = false;
    bool verbose = false;

    // 解析命令行参数
    if (argc < 2) {
        printUsage(argv[0]);
        return 1;
    }
    
    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "-h" || arg == "--help") {
            printUsage(argv[0]);
            return 0;
        } else if (arg == "-w" && i + 1 < argc) {
            windowSize = std::stoul(argv[++i]);
        } else if (arg == "-o" && i + 1 < argc) {
            outputFile = argv[++i];
        } else if (arg == "-j") {
            jsonOutput = true;
        } else if (arg == "-v") {
            verbose = true;
        } else if (arg[0] != '-') {
            recordDir = arg;
        }
    }
    
    // 设置日志级别
    if (verbose) {
        Logger::getInstance().setLevel(LogLevel::DEBUG);
    } else {
        Logger::getInstance().setLevel(LogLevel::INFO);
    }
    
    LOG_INFO("中医病历重复片段检测系统启动");
    LOG_INFO("病历目录: " + recordDir);
    LOG_INFO("子串长度: " + std::to_string(windowSize));
    
    // 解析病历文件
    std::vector<MedicalRecord> records = RecordParser::parseFromDirectory(recordDir);
    
    if (records.empty()) {
        LOG_ERROR("未找到有效的病历文件，请检查目录路径和文件格式");
        return 1;
    }
    
    LOG_INFO("成功加载 " + std::to_string(records.size()) + " 份病历");
    
    // 创建检测器并添加病历
    DuplicateDetector detector(windowSize);
    detector.addRecords(records);
    
    // 执行查重检测
    std::vector<DuplicateReport> reports = detector.detectAllDuplicates();
    
    // 生成报告
    std::string reportContent;
    if (jsonOutput) {
        reportContent = ReportGenerator::generateJsonSummary(reports);
    } else {
        reportContent = ReportGenerator::generateSummaryReport(reports);
    }
    
    // 输出报告
    std::cout << reportContent;
    
    // 保存到文件
    if (!outputFile.empty()) {
        std::ofstream file(outputFile);
        if (file.is_open()) {
            file << reportContent;
            file.close();
            LOG_INFO("报告已保存到: " + outputFile);
        } else {
            LOG_ERROR("无法创建输出文件: " + outputFile);
        }
    }
    
    LOG_INFO("检测完成");
    return 0;
}
