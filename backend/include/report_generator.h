/**
 * @file report_generator.h
 * @brief 报告生成模块 - 生成标准化查重报告
 */
#ifndef REPORT_GENERATOR_H
#define REPORT_GENERATOR_H

#include "types.h"
#include <string>
#include <vector>

namespace tcm {

class ReportGenerator {
public:
    /**
     * @brief 生成单个病历的查重报告（控制台输出格式）
     * @param report 查重报告数据
     * @return 格式化的报告字符串
     */
    static std::string generateConsoleReport(const DuplicateReport& report);

    /**
     * @brief 生成多个病历的汇总查重报告
     * @param reports 查重报告列表
     * @return 格式化的汇总报告字符串
     */
    static std::string generateSummaryReport(const std::vector<DuplicateReport>& reports);

    /**
     * @brief 将查重报告保存到文件
     * @param report 查重报告数据
     * @param filePath 输出文件路径
     * @return 是否保存成功
     */
    static bool saveReportToFile(const DuplicateReport& report, const std::string& filePath);

    /**
     * @brief 将汇总报告保存到文件
     * @param reports 查重报告列表
     * @param filePath 输出文件路径
     * @return 是否保存成功
     */
    static bool saveSummaryToFile(const std::vector<DuplicateReport>& reports, 
                                  const std::string& filePath);

    /**
     * @brief 生成JSON格式的查重报告
     * @param report 查重报告数据
     * @return JSON格式字符串
     */
    static std::string generateJsonReport(const DuplicateReport& report);

    /**
     * @brief 生成JSON格式的汇总报告
     * @param reports 查重报告列表
     * @return JSON格式字符串
     */
    static std::string generateJsonSummary(const std::vector<DuplicateReport>& reports);

private:
    /**
     * @brief 转义JSON字符串中的特殊字符
     * @param str 原始字符串
     * @return 转义后的字符串
     */
    static std::string escapeJson(const std::string& str);

    /**
     * @brief 格式化重复率为百分比字符串
     * @param rate 重复率（0-1）
     * @return 百分比字符串
     */
    static std::string formatPercentage(double rate);
};

} // namespace tcm

#endif // REPORT_GENERATOR_H
