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
#include <cctype>
#include <climits>

using namespace tcm;

// 严格解析窗口大小字符串：只接受纯十进制正整数，拒绝任何脏输入
// （如 "10abc"、"+5"、"1e3"、"10.5"、"0"、"-1"、空串等）。
// 成功返回 true 并写出结果；失败返回 false 并写出错误信息。
static bool parseWindowSize(const std::string& raw, size_t& out, std::string& err) {
    size_t s = 0;
    while (s < raw.size() && std::isspace(static_cast<unsigned char>(raw[s]))) ++s;
    size_t e = raw.size();
    while (e > s && std::isspace(static_cast<unsigned char>(raw[e - 1]))) --e;
    std::string tok = raw.substr(s, e - s);

    if (tok.empty()) {
        err = "窗口大小不能为空";
        return false;
    }
    // 必须全是数字；拒绝前导 +/-、小数点、科学计数、字母等
    for (char c : tok) {
        if (!std::isdigit(static_cast<unsigned char>(c))) {
            err = "窗口大小必须是正整数（得到: '" + raw + "'）";
            return false;
        }
    }
    // 全零或前导零后为 0 视为非法（必须 >= 1）；允许前导零如 "007" 但值为 0 时拒绝
    if (tok.find_first_not_of('0') == std::string::npos) {
        err = "窗口大小必须 >= 1（得到: " + raw + "）";
        return false;
    }
    // 手动累加，检测溢出 SIZE_MAX
    unsigned long long val = 0;
    for (char c : tok) {
        unsigned long long digit = static_cast<unsigned long long>(c - '0');
        if (val > (ULLONG_MAX - digit) / 10ULL) {
            err = "窗口大小过大（超过可表示范围）";
            return false;
        }
        val = val * 10ULL + digit;
    }
    out = static_cast<size_t>(val);
    return true;
}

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
        } else if (arg == "-w") {
            if (i + 1 >= argc) {
                std::cerr << "错误: 选项 -w 需要一个参数（窗口大小，正整数）\n";
                return 1;
            }
            std::string wStr = argv[++i];
            // 如果 -w 后面跟的是另一个选项（以 - 开头），视为缺参
            if (!wStr.empty() && wStr[0] == '-') {
                std::cerr << "错误: 选项 -w 缺少参数值（得到的是选项 '" << wStr << "'）\n";
                return 1;
            }
            size_t parsed = 0;
            std::string err;
            if (!parseWindowSize(wStr, parsed, err)) {
                std::cerr << "错误: " << err << "\n";
                return 1;
            }
            windowSize = parsed;
        } else if (arg == "-o") {
            if (i + 1 >= argc) {
                std::cerr << "错误: 选项 -o 需要一个参数（输出文件路径）\n";
                return 1;
            }
            std::string path = argv[++i];
            if (!path.empty() && path[0] == '-') {
                std::cerr << "错误: 选项 -o 缺少参数值（得到的是选项 '" << path << "'）\n";
                return 1;
            }
            outputFile = path;
        } else if (arg == "-j") {
            jsonOutput = true;
        } else if (arg == "-v") {
            verbose = true;
        } else if (!arg.empty() && arg[0] == '-') {
            std::cerr << "错误: 未知选项 '" << arg << "'，使用 -h 查看帮助\n";
            return 1;
        } else {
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
