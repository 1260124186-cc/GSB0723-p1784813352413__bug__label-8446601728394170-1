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
            oss << "  来源病历: " << frag.sourcesJoined() << "\n";
            // 截取内容预览（最多50字符）
            std::string preview = frag.content;
            if (preview.length() > 150) {
                preview = preview.substr(0, 150) + "...";
            }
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
            // 汇总所有片段的来源ID（逐个ID并入集合，避免把拼接串当作单一元素
            // 导致同一来源重复出现或串台）
            std::set<std::string> sources;
            for (const auto& frag : report.fragments) {
                sources.insert(frag.sourceRecordIds.begin(),
                               frag.sourceRecordIds.end());
            }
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
        oss << "      \"sourceRecordId\": \"" << escapeJson(frag.sourcesJoined()) << "\",\n";
        std::string preview = frag.content.length() > 100 ? frag.content.substr(0, 100) + "..." : frag.content;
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
