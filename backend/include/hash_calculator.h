/**
 * @file hash_calculator.h
 * @brief 哈希计算模块 - 基于Rabin-Karp算法实现滚动哈希
 */
#ifndef HASH_CALCULATOR_H
#define HASH_CALCULATOR_H

#include "types.h"
#include <string>
#include <vector>

namespace tcm {

class HashCalculator {
public:
    /**
     * @brief 构造函数
     * @param windowSize 滑动窗口大小（子串长度，默认100字符）
     * @param base 哈希基数
     * @param mod 哈希模数
     */
    explicit HashCalculator(size_t windowSize = kDefaultWindowSize, 
                           uint64_t base = kHashBase, 
                           uint64_t mod = kHashMod);

    /**
     * @brief 计算字符串的初始哈希值
     * @param text UTF-32编码的文本
     * @return 哈希值
     */
    uint64_t computeInitialHash(const std::u32string& text) const;

    /**
     * @brief 滚动计算下一个哈希值
     * @param prevHash 前一个哈希值
     * @param oldChar 移出窗口的字符
     * @param newChar 移入窗口的字符
     * @return 新的哈希值
     */
    uint64_t rollHash(uint64_t prevHash, char32_t oldChar, char32_t newChar) const;

    /**
     * @brief 对病历内容生成所有子串及其哈希值
     * @param record 病历信息
     * @return 子串列表（包含哈希值）
     */
    std::vector<Substring> generateSubstrings(const MedicalRecord& record) const;

    /**
     * @brief 获取窗口大小
     * @return 窗口大小
     */
    size_t getWindowSize() const { return windowSize_; }

private:
    size_t windowSize_;    // 滑动窗口大小
    uint64_t base_;        // 哈希基数
    uint64_t mod_;         // 哈希模数
    uint64_t basePow_;     // base^(windowSize-1) mod mod，用于滚动计算

    /**
     * @brief 计算 base^exp mod mod
     * @param base 底数
     * @param exp 指数
     * @param mod 模数
     * @return 结果
     */
    uint64_t powerMod(uint64_t base, uint64_t exp, uint64_t mod) const;
};

} // namespace tcm

#endif // HASH_CALCULATOR_H
