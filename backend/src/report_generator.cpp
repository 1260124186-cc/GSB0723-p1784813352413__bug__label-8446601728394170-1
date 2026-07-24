/**
 * @file report_generator.cpp
 * @brief 报告生成模块实现
 */
#include "report_generator.h"
#include "record_parser.h"
#include "logger.h"
#include <fstream>
#include <sstream>
#include <iomanip>
#include <set>

namespace tcm {

namespace {

// 从逗号分隔的来源字符串中解析出独立病历ID集合
std::set<std::string> extractSourceSet(const DuplicateReport& report) {
    std::set<std::string> sources;
    for (const auto& frag : report.fragments) {
        std::istringstream iss(frag.sourceRecordId);
        std::string token;
        while (std::getline(iss, token, ',')) {
            size_t s = token.find_first_not_of(" \t\r\n");
            size_t e = token.find_last_not_of(" \t\r\n");
            if (s != std::string::npos) {
                sources.insert(token.substr(s, e - s + 1));
            }
        }
    }
    return sources;
}

// 将集合格式化为 ", " 连接的字符串
std::string formatSourceSet(const std::set<std::string>& sources) {
    std::string out;
    for (auto it = sources.begin(); it != sources.end(); ++it) {
        if (it != sources.begin()) out += ", ";
        out += *it;
    }
    return out;
}

// 按字符数（非字节）安全截断UTF-8文本，避免切断多字节字符
std::string truncateUtf8(const std::string& utf8, size_t maxChars) {
    std::u32string u32 = RecordParser::utf8ToUtf32(utf8);
    if (u32.length() <= maxChars) return utf8;
    return RecordParser::utf32ToUtf8(u32.substr(0, maxChars)) + "...";
}

// 单条病历的片段详情文本
std::string formatFragments(const DuplicateReport& report) {
    std::ostringstream oss;
    if (report.fragments.empty()) {
        oss << "未发现重复片段\n";
    } else {
        oss << "重复片段详情:\n";
        int idx = 1;
        for (const auto& frag : report.fragments) {
            oss << "  [" << idx++ << "] 起始位置=" << frag.startPos
                << ", 长度=" << frag.length << "字符"
                << ", 来源=" << frag.sourceRecordId << "\n";
            oss << "      内容: " << truncateUtf8(frag.content, 80) << "\n";
        }
    }
    return oss.str();
}

// 单条病历的聚合来源列表
std::string formatSources(const DuplicateReport& report) {
    std::set<std::string> sources = extractSourceSet(report);
    if (sources.empty()) return "无";
    return formatSourceSet(sources);
}

} // namespace

std::string ReportGenerator::formatPercentage(double rate) {
    std::ostringstream oss;
    oss << std::fixed << std::setprecision(2) << (rate * 100) << "%";
    return oss.str();
}

std::string ReportGenerator::escapeJson(const std::string& str) {
    std::string result;
    for (char c : str) {
        switch (c) {
            case '"': result += "\\\""; break;
            case '\\': result += "\\\\"; break;
            case '\n': result += "\\n"; break;
            case '\r': result += "\\r"; break;
            case '\t': result += "\\t"; break;
            default: result += c;
        }
    }
    return result;
}

std::string ReportGenerator::generateConsoleReport(const DuplicateReport& report) {
    std::ostringstream oss;
    oss << "\n========================================\n";
    oss << "          病历查重报告\n";
    oss << "========================================\n";
    oss << "病历ID: " << report.recordId << "\n";
    oss << "总字符数: " << report.totalChars << "\n";
    oss << "重复率: " << formatPercentage(report.duplicateRate) << "\n";
    oss << "重复片段数: " << report.fragments.size() << "\n";
    oss << "重复来源: " << formatSources(report) << "\n";
    oss << "----------------------------------------\n";
    oss << formatFragments(report);
    oss << "========================================\n";
    return oss.str();
}

std::string ReportGenerator::generateSummaryReport(const std::vector<DuplicateReport>& reports) {
    std::ostringstream oss;
    oss << "\n╔══════════════════════════════════════════╗\n";
    oss << "║        病历查重汇总报告                  ║\n";
    oss << "╚══════════════════════════════════════════╝\n\n";
    oss << "检测病历总数: " << reports.size() << "\n\n";

    for (const auto& report : reports) {
        oss << "┌──────────────────────────────────────────┐\n";
        oss << "│ 病历ID: " << report.recordId << "\n";
        oss << "│ 总字符数: " << report.totalChars << "\n";
        oss << "│ 重复率: " << formatPercentage(report.duplicateRate) << "\n";
        oss << "│ 重复片段数: " << report.fragments.size() << "\n";
        oss << "│ 重复来源: " << formatSources(report) << "\n";
        oss << "└──────────────────────────────────────────┘\n";

        // 与单条报告保持一致，输出片段详情，避免来源/位置只在单条报告可见
        std::string fragText = formatFragments(report);
        std::istringstream fiss(fragText);
        std::string line;
        while (std::getline(fiss, line)) {
            oss << "  " << line << "\n";
        }
        oss << "\n";
    }
    return oss.str();
}

bool ReportGenerator::saveReportToFile(const DuplicateReport& report, const std::string& filePath) {
    std::ofstream file(filePath);
    if (!file.is_open()) {
        LOG_ERROR("无法创建报告文件: " + filePath);
        return false;
    }
    file << generateConsoleReport(report);
    file.close();
    LOG_INFO("报告已保存到: " + filePath);
    return true;
}

bool ReportGenerator::saveSummaryToFile(const std::vector<DuplicateReport>& reports,
                                        const std::string& filePath) {
    std::ofstream file(filePath);
    if (!file.is_open()) {
        LOG_ERROR("无法创建汇总报告文件: " + filePath);
        return false;
    }
    file << generateSummaryReport(reports);
    file.close();
    LOG_INFO("汇总报告已保存到: " + filePath);
    return true;
}

std::string ReportGenerator::generateJsonReport(const DuplicateReport& report) {
    std::ostringstream oss;
    oss << "{\n";
    oss << "  \"recordId\": \"" << escapeJson(report.recordId) << "\",\n";
    oss << "  \"totalChars\": " << report.totalChars << ",\n";
    oss << "  \"duplicateRate\": " << std::fixed << std::setprecision(4) << report.duplicateRate << ",\n";
    oss << "  \"duplicateRatePercent\": \"" << formatPercentage(report.duplicateRate) << "\",\n";
    oss << "  \"fragments\": [\n";

    for (size_t i = 0; i < report.fragments.size(); ++i) {
        const auto& frag = report.fragments[i];
        oss << "    {\n";
        oss << "      \"startPos\": " << frag.startPos << ",\n";
        oss << "      \"length\": " << frag.length << ",\n";
        oss << "      \"sourceRecordId\": \"" << escapeJson(frag.sourceRecordId) << "\",\n";
        oss << "      \"contentPreview\": \"" << escapeJson(truncateUtf8(frag.content, 100)) << "\"\n";
        oss << "    }" << (i < report.fragments.size() - 1 ? "," : "") << "\n";
    }
    oss << "  ]\n}\n";
    return oss.str();
}

std::string ReportGenerator::generateJsonSummary(const std::vector<DuplicateReport>& reports) {
    std::ostringstream oss;
    oss << "{\n  \"totalRecords\": " << reports.size() << ",\n  \"reports\": [\n";
    for (size_t i = 0; i < reports.size(); ++i) {
        oss << "    " << generateJsonReport(reports[i]);
        if (i < reports.size() - 1) oss << ",";
        oss << "\n";
    }
    oss << "  ]\n}\n";
    return oss.str();
}

} // namespace tcm
