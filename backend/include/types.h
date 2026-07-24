/**
 * @file types.h
 * @brief 核心数据类型定义
 */
#ifndef TYPES_H
#define TYPES_H

#include <string>
#include <vector>
#include <set>
#include <cstdint>

namespace tcm {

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
    // 来源病历ID集合（一个片段可能同时匹配多份来源病历，使用有序集合精确去重，
    // 避免用逗号拼接字符串+子串包含判断导致的来源串台/丢失/误合并）
    std::set<std::string> sourceRecordIds;
    std::string content;      // 重复内容

    // 返回来源ID的可读拼接（按ID字典序，稳定输出）
    std::string sourcesJoined() const {
        std::string result;
        bool first = true;
        for (const auto& id : sourceRecordIds) {
            if (!first) result += ", ";
            result += id;
            first = false;
        }
        return result;
    }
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

} // namespace tcm

#endif // TYPES_H
