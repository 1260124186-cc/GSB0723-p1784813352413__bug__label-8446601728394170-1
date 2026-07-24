/**
 * @file report_generator.cpp
 * @brief 报告生成模块实现
 */
#include "report_generator.h"
#include "logger.h"
#include <fstream>
#include <sstream>
#include <iomanip>
#include <set>

namespace tcm {

// 按字符数安全截断UTF-8字符串，不会切断多字节字符
static std::string utf8Truncate(const std::string& str, size_t maxChars) {
    if (str.empty()) return str;
    size_t charCount = 0;
    size_t bytePos = 0;
    while (bytePos < str.length() && charCount < maxChars) {
        unsigned char c = static_cast<unsigned char>(str[bytePos]);
        size_t charLen = 1;
        if ((c & 0x80) == 0) charLen = 1;
        else if ((c & 0xE0) == 0xC0) charLen = 2;
        else if ((c & 0xF0) == 0xE0) charLen = 3;
        else if ((c & 0xF8) == 0xF0) charLen = 4;
        else charLen = 1;
        if (bytePos + charLen > str.length()) break;
        bytePos += charLen;
        charCount++;
    }
    if (bytePos >= str.length()) return str;
    return str.substr(0, bytePos) + "...";
}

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
    oss << "----------------------------------------\n";
    
    if (report.fragments.empty()) {
        oss << "未发现重复片段\n";
    } else {
        oss << "重复片段详情:\n";
        int idx = 1;
        for (const auto& frag : report.fragments) {
            oss << "\n[片段 " << idx++ << "]\n";
            oss << "  起始位置: " << frag.startPos << "\n";
            oss << "  长度: " << frag.length << " 字符\n";
            oss << "  来源病历: " << frag.sourceRecordId << "\n";
            // 截取内容预览（最多50字符，UTF-8安全）
            std::string preview = utf8Truncate(frag.content, 50);
            oss << "  内容预览: " << preview << "\n";
        }
    }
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
        
        if (!report.fragments.empty()) {
            oss << "│ 重复来源: ";
            std::set<std::string> sources = collectAllSources(report.fragments);
            bool first = true;
            for (const auto& src : sources) {
                if (!first) oss << ", ";
                oss << src;
                first = false;
            }
            oss << "\n";
        }
        oss << "└──────────────────────────────────────────┘\n\n";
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
        std::string preview = utf8Truncate(frag.content, 100);
        oss << "      \"contentPreview\": \"" << escapeJson(preview) << "\"\n";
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
