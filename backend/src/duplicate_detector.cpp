/**
 * @file duplicate_detector.cpp
 * @brief 重复检测模块实现
 */
#include "duplicate_detector.h"
#include "record_parser.h"
#include "logger.h"
#include <algorithm>
#include <set>

namespace tcm {

DuplicateDetector::DuplicateDetector(size_t windowSize)
    : hashCalculator_(windowSize) {
    LOG_INFO("重复检测器初始化，子串长度: " + std::to_string(windowSize));
}

void DuplicateDetector::addRecord(const MedicalRecord& record) {
    if (record.id.empty() || record.content.empty()) {
        LOG_WARNING("跳过无效病历（ID或内容为空）");
        return;
    }
    
    // 生成子串并添加到哈希表
    std::vector<Substring> substrings = hashCalculator_.generateSubstrings(record);
    
    for (const auto& sub : substrings) {
        hashTable_[sub.hashValue].push_back(sub);
    }
    
    records_.push_back(record);
    LOG_INFO("添加病历: " + record.id + ", 生成 " + 
            std::to_string(substrings.size()) + " 个子串");
}

void DuplicateDetector::addRecords(const std::vector<MedicalRecord>& records) {
    for (const auto& record : records) {
        addRecord(record);
    }
}

bool DuplicateDetector::exactMatch(const std::u32string& s1, const std::u32string& s2) const {
    if (s1.length() != s2.length()) {
        return false;
    }
    
    for (size_t i = 0; i < s1.length(); ++i) {
        if (s1[i] != s2[i]) {
            return false;
        }
    }
    
    return true;
}

std::vector<DuplicateFragment> DuplicateDetector::mergeOverlappingFragments(
    std::vector<DuplicateFragment>& fragments) const {
    
    if (fragments.empty()) {
        return fragments;
    }
    
    // 按起始位置排序
    std::sort(fragments.begin(), fragments.end(),
              [](const DuplicateFragment& a, const DuplicateFragment& b) {
                  return a.startPos < b.startPos;
              });
    
    std::vector<DuplicateFragment> merged;
    merged.push_back(fragments[0]);
    
    for (size_t i = 1; i < fragments.size(); ++i) {
        DuplicateFragment& last = merged.back();
        const DuplicateFragment& current = fragments[i];
        
        // 检查是否重叠
        if (current.startPos <= last.startPos + last.length) {
            // 合并重叠片段
            size_t newEnd = std::max(last.startPos + last.length,
                                     current.startPos + current.length);
            last.length = newEnd - last.startPos;
            // 合并来源ID（如果不同）
            if (last.sourceRecordId.find(current.sourceRecordId) == std::string::npos) {
                last.sourceRecordId += ", " + current.sourceRecordId;
            }
        } else {
            merged.push_back(current);
        }
    }
    
    return merged;
}

double DuplicateDetector::calculateDuplicateRate(
    const std::vector<DuplicateFragment>& fragments, size_t totalChars) const {
    
    if (totalChars == 0) {
        return 0.0;
    }
    
    size_t duplicateChars = 0;
    for (const auto& frag : fragments) {
        duplicateChars += frag.length;
    }
    
    return static_cast<double>(duplicateChars) / static_cast<double>(totalChars);
}

DuplicateReport DuplicateDetector::detectDuplicates(const MedicalRecord& record) {
    DuplicateReport report;
    report.recordId = record.id;
    
    std::u32string content32 = RecordParser::utf8ToUtf32(record.content);
    report.totalChars = content32.length();
    
    if (content32.length() < hashCalculator_.getWindowSize()) {
        LOG_WARNING("病历 " + record.id + " 正文长度不足，无法进行查重");
        report.duplicateRate = 0.0;
        return report;
    }
    
    // 生成当前病历的子串
    std::vector<Substring> substrings = hashCalculator_.generateSubstrings(record);
    
    std::vector<DuplicateFragment> allFragments;
    
    // 对每个子串查找哈希匹配
    for (const auto& sub : substrings) {
        auto it = hashTable_.find(sub.hashValue);
        if (it == hashTable_.end()) {
            continue;
        }
        
        // 遍历所有哈希值相同的子串
        for (const auto& match : it->second) {
            // 跳过同一病历的子串
            if (match.recordId == record.id) {
                continue;
            }
            
            // 精确比对排除哈希碰撞
            if (exactMatch(sub.text, match.text)) {
                DuplicateFragment frag;
                frag.startPos = sub.startPos;
                frag.length = hashCalculator_.getWindowSize();
                frag.sourceRecordId = match.recordId;
                frag.content = RecordParser::utf32ToUtf8(sub.text);
                
                allFragments.push_back(frag);
                
                LOG_DEBUG("发现重复片段: 位置=" + std::to_string(sub.startPos) + 
                         ", 来源=" + match.recordId);
            }
        }
    }
    
    // 合并重叠片段
    report.fragments = mergeOverlappingFragments(allFragments);
    
    // 计算重复率
    report.duplicateRate = calculateDuplicateRate(report.fragments, report.totalChars);
    
    LOG_INFO("病历 " + record.id + " 查重完成: 重复率=" + 
            std::to_string(report.duplicateRate * 100) + "%, 重复片段数=" + 
            std::to_string(report.fragments.size()));
    
    return report;
}

std::vector<DuplicateReport> DuplicateDetector::detectAllDuplicates() {
    std::vector<DuplicateReport> reports;
    
    LOG_INFO("开始对 " + std::to_string(records_.size()) + " 份病历进行查重...");
    
    for (const auto& record : records_) {
        DuplicateReport report = detectDuplicates(record);
        reports.push_back(report);
    }
    
    return reports;
}

void DuplicateDetector::clear() {
    hashTable_.clear();
    records_.clear();
    LOG_INFO("检测库已清空");
}

} // namespace tcm
