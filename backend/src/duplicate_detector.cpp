/**
 * @file duplicate_detector.cpp
 * @brief 重复检测模块实现
 */
#include "duplicate_detector.h"
#include "record_parser.h"
#include "logger.h"
#include <algorithm>
#include <set>
#include <sstream>

namespace tcm {

DuplicateDetector::DuplicateDetector(size_t windowSize)
    : hashCalculator_(windowSize) {
    LOG_INFO("重复检测器初始化，子串长度: " + std::to_string(hashCalculator_.getWindowSize()));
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
    std::vector<DuplicateFragment>& fragments,
    const std::u32string& content32) const {
    
    if (fragments.empty()) {
        return fragments;
    }
    
    // 按起始位置排序
    std::sort(fragments.begin(), fragments.end(),
              [](const DuplicateFragment& a, const DuplicateFragment& b) {
                  return a.startPos < b.startPos;
              });
    
    std::vector<DuplicateFragment> merged;
    
    // 初始化第一个片段
    std::set<std::string> currentSources = splitSourceIds(fragments[0].sourceRecordId);
    size_t currentStart = fragments[0].startPos;
    size_t currentEnd = fragments[0].startPos + fragments[0].length;
    
    for (size_t i = 1; i < fragments.size(); ++i) {
        const DuplicateFragment& current = fragments[i];
        size_t currentFragEnd = current.startPos + current.length;
        
        // 检查是否重叠或相邻
        if (current.startPos <= currentEnd) {
            // 合并：扩展结束位置，合并来源
            currentEnd = std::max(currentEnd, currentFragEnd);
            std::set<std::string> fragSources = splitSourceIds(current.sourceRecordId);
            currentSources.insert(fragSources.begin(), fragSources.end());
        } else {
            // 不重叠，保存当前合并片段
            DuplicateFragment frag;
            frag.startPos = currentStart;
            frag.length = currentEnd - currentStart;
            frag.sourceRecordId = joinSourceIds(currentSources);
            size_t extractLen = std::min(frag.length, content32.length() - currentStart);
            frag.content = RecordParser::utf32ToUtf8(content32.substr(currentStart, extractLen));
            merged.push_back(frag);
            
            // 开始新片段
            currentSources = splitSourceIds(current.sourceRecordId);
            currentStart = current.startPos;
            currentEnd = currentFragEnd;
        }
    }
    
    // 保存最后一个合并片段
    DuplicateFragment lastFrag;
    lastFrag.startPos = currentStart;
    lastFrag.length = currentEnd - currentStart;
    lastFrag.sourceRecordId = joinSourceIds(currentSources);
    size_t extractLen = std::min(lastFrag.length, content32.length() - currentStart);
    lastFrag.content = RecordParser::utf32ToUtf8(content32.substr(currentStart, extractLen));
    merged.push_back(lastFrag);
    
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
    
    // 对每个子串查找哈希匹配，同一位置的多个来源合并为一个片段
    for (const auto& sub : substrings) {
        auto it = hashTable_.find(sub.hashValue);
        if (it == hashTable_.end()) {
            continue;
        }
        
        std::set<std::string> sourcesAtPos;
        // 遍历所有哈希值相同的子串
        for (const auto& match : it->second) {
            if (match.recordId == record.id) continue;
            if (exactMatch(sub.text, match.text)) {
                sourcesAtPos.insert(match.recordId);
            }
        }
        
        if (!sourcesAtPos.empty()) {
            DuplicateFragment frag;
            frag.startPos = sub.startPos;
            frag.length = hashCalculator_.getWindowSize();
            frag.sourceRecordId = joinSourceIds(sourcesAtPos);
            frag.content = RecordParser::utf32ToUtf8(sub.text);
            allFragments.push_back(frag);
            
            LOG_DEBUG("发现重复片段: 位置=" + std::to_string(sub.startPos) + 
                     ", 来源=" + frag.sourceRecordId);
        }
    }
    
    // 合并重叠片段
    report.fragments = mergeOverlappingFragments(allFragments, content32);
    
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
