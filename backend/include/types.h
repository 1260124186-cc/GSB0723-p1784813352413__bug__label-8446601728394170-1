/**
 * @file types.h
 * @brief 核心数据类型定义与全局常量
 */
#ifndef TYPES_H
#define TYPES_H

#include <string>
#include <vector>
#include <cstdint>
#include <cstddef>
#include <set>
#include <sstream>

namespace tcm {

// 窗口参数常量（全链路统一）
static const size_t kDefaultWindowSize = 100;
static const size_t kMinWindowSize     = 1;
static const size_t kMaxWindowSize     = 1000;

// 哈希算法常量
static const uint64_t kHashBase = 31;
static const uint64_t kHashMod  = 1000000007ULL;

// 病历信息结构
struct MedicalRecord {
    std::string id;           // 病历ID
    std::string content;      // 正文内容（从"主诉："开始）
    std::string rawContent;   // 原始完整内容
};

// 子串信息结构
struct Substring {
    std::string recordId;     // 所属病历ID
    size_t startPos;          // 起始位置（字符索引）
    std::u32string text;      // 子串内容（UTF-32便于处理中文）
    uint64_t hashValue;       // 哈希值
};

// 重复片段信息
struct DuplicateFragment {
    size_t startPos;          // 在当前病历中的起始位置
    size_t length;            // 重复片段长度（字符数）
    std::string sourceRecordId; // 来源病历ID（多个来源用", "分隔）
    std::string content;      // 重复内容
};

// 查重报告
struct DuplicateReport {
    std::string recordId;     // 病历ID
    size_t totalChars;        // 总字符数
    double duplicateRate;     // 重复率
    std::vector<DuplicateFragment> fragments; // 重复片段列表
};

// 哈希匹配项
struct HashMatch {
    std::string recordId;
    size_t startPos;
};

// ========== 来源ID聚合工具（全链路统一规则） ==========

// 来源ID之间的分隔符（统一为", "）
static const char* kSourceSeparator = ", ";

// 将逗号分隔的来源ID字符串拆分为有序集合（去重、按字典序排列）
inline std::set<std::string> splitSourceIds(const std::string& s) {
    std::set<std::string> result;
    if (s.empty()) return result;
    std::istringstream iss(s);
    std::string token;
    while (std::getline(iss, token, ',')) {
        size_t first = token.find_first_not_of(" \t\r\n");
        size_t last = token.find_last_not_of(" \t\r\n");
        if (first != std::string::npos) {
            result.insert(token.substr(first, last - first + 1));
        }
    }
    return result;
}

// 将来源ID集合合并为逗号分隔字符串
inline std::string joinSourceIds(const std::set<std::string>& sources) {
    std::string result;
    bool first = true;
    for (const auto& src : sources) {
        if (!first) result += kSourceSeparator;
        result += src;
        first = false;
    }
    return result;
}

// 从一组片段中提取所有去重后的来源ID
inline std::set<std::string> collectAllSources(const std::vector<DuplicateFragment>& fragments) {
    std::set<std::string> allSources;
    for (const auto& frag : fragments) {
        std::set<std::string> fragSources = splitSourceIds(frag.sourceRecordId);
        allSources.insert(fragSources.begin(), fragSources.end());
    }
    return allSources;
}

} // namespace tcm

#endif // TYPES_H
