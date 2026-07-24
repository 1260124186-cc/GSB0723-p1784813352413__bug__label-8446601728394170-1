/**
 * @file duplicate_detector.h
 * @brief 重复检测模块 - 通过哈希表匹配和精确比对检测重复片段
 */
#ifndef DUPLICATE_DETECTOR_H
#define DUPLICATE_DETECTOR_H

#include "types.h"
#include "hash_calculator.h"
#include <unordered_map>
#include <vector>
#include <string>

namespace tcm {

class DuplicateDetector {
public:
    /**
     * @brief 构造函数
     * @param windowSize 子串长度（默认100字符）
     */
    explicit DuplicateDetector(size_t windowSize = kDefaultWindowSize);

    /**
     * @brief 添加病历到检测库
     * @param record 病历信息
     */
    void addRecord(const MedicalRecord& record);

    /**
     * @brief 批量添加病历
     * @param records 病历列表
     */
    void addRecords(const std::vector<MedicalRecord>& records);

    /**
     * @brief 检测单个病历的重复片段
     * @param record 待检测病历
     * @return 查重报告
     */
    DuplicateReport detectDuplicates(const MedicalRecord& record);

    /**
     * @brief 检测所有已添加病历的重复情况
     * @return 所有病历的查重报告
     */
    std::vector<DuplicateReport> detectAllDuplicates();

    /**
     * @brief 清空检测库
     */
    void clear();

    /**
     * @brief 获取已添加的病历数量
     * @return 病历数量
     */
    size_t getRecordCount() const { return records_.size(); }

private:
    HashCalculator hashCalculator_;
    
    // 哈希表：哈希值 -> [(病历ID, 起始位置, 子串内容)]
    std::unordered_map<uint64_t, std::vector<Substring>> hashTable_;
    
    // 已添加的病历
    std::vector<MedicalRecord> records_;

    /**
     * @brief 精确比对两个子串是否完全相同
     * @param s1 子串1
     * @param s2 子串2
     * @return 是否完全相同
     */
    bool exactMatch(const std::u32string& s1, const std::u32string& s2) const;

    /**
     * @brief 合并重叠的重复片段
     * @param fragments 原始重复片段列表
     * @param content32 当前病历的UTF-32正文内容（用于提取合并后的片段文本）
     * @return 合并后的片段列表
     */
    std::vector<DuplicateFragment> mergeOverlappingFragments(
        std::vector<DuplicateFragment>& fragments,
        const std::u32string& content32) const;

    /**
     * @brief 计算重复率
     * @param fragments 合并后的重复片段
     * @param totalChars 总字符数
     * @return 重复率
     */
    double calculateDuplicateRate(const std::vector<DuplicateFragment>& fragments,
                                  size_t totalChars) const;
};

} // namespace tcm

#endif // DUPLICATE_DETECTOR_H
