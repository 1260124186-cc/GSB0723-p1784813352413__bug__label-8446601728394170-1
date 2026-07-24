/**
 * @file hash_calculator.cpp
 * @brief 哈希计算模块实现 - Rabin-Karp滚动哈希算法
 */
#include "hash_calculator.h"
#include "record_parser.h"
#include "logger.h"

namespace tcm {

HashCalculator::HashCalculator(size_t windowSize, uint64_t base, uint64_t mod)
    : base_(base), mod_(mod) {
    // 在构造函数入口统一校验窗口大小，保证全链路一致
    if (windowSize < kMinWindowSize) {
        windowSize_ = kMinWindowSize;
    } else if (windowSize > kMaxWindowSize) {
        windowSize_ = kMaxWindowSize;
    } else {
        windowSize_ = windowSize;
    }
    // 预计算 base^(windowSize-1) mod mod
    basePow_ = powerMod(base_, windowSize_ - 1, mod_);
    LOG_DEBUG("哈希计算器初始化: 窗口大小=" + std::to_string(windowSize_) + 
              ", 基数=" + std::to_string(base_) + 
              ", 模数=" + std::to_string(mod_));
}

uint64_t HashCalculator::powerMod(uint64_t base, uint64_t exp, uint64_t mod) const {
    uint64_t result = 1;
    base %= mod;
    
    while (exp > 0) {
        if (exp & 1) {
            result = (result * base) % mod;
        }
        exp >>= 1;
        base = (base * base) % mod;
    }
    
    return result;
}

uint64_t HashCalculator::computeInitialHash(const std::u32string& text) const {
    if (text.length() < windowSize_) {
        return 0;
    }
    
    uint64_t hash = 0;
    for (size_t i = 0; i < windowSize_; ++i) {
        hash = (hash * base_ + static_cast<uint64_t>(text[i])) % mod_;
    }
    
    return hash;
}

uint64_t HashCalculator::rollHash(uint64_t prevHash, char32_t oldChar, char32_t newChar) const {
    // 滚动哈希公式：
    // newHash = ((prevHash - oldChar * base^(windowSize-1)) * base + newChar) mod mod
    
    uint64_t oldContribution = (static_cast<uint64_t>(oldChar) * basePow_) % mod_;
    
    // 处理减法可能产生的负数
    uint64_t hash = prevHash;
    if (hash < oldContribution) {
        hash += mod_;
    }
    hash = (hash - oldContribution) % mod_;
    
    // 乘以base并加上新字符
    hash = (hash * base_ + static_cast<uint64_t>(newChar)) % mod_;
    
    return hash;
}

std::vector<Substring> HashCalculator::generateSubstrings(const MedicalRecord& record) const {
    std::vector<Substring> substrings;
    
    // 将UTF-8内容转换为UTF-32以正确处理中文字符
    std::u32string content32 = RecordParser::utf8ToUtf32(record.content);
    
    if (content32.length() < windowSize_) {
        LOG_WARNING("病历 " + record.id + " 正文长度不足 " + 
                   std::to_string(windowSize_) + " 字符，跳过子串生成");
        return substrings;
    }
    
    // 计算第一个窗口的哈希值
    uint64_t hash = computeInitialHash(content32);
    
    // 添加第一个子串
    Substring sub;
    sub.recordId = record.id;
    sub.startPos = 0;
    sub.text = content32.substr(0, windowSize_);
    sub.hashValue = hash;
    substrings.push_back(sub);
    
    // 滚动计算后续子串的哈希值
    for (size_t i = 1; i <= content32.length() - windowSize_; ++i) {
        char32_t oldChar = content32[i - 1];
        char32_t newChar = content32[i + windowSize_ - 1];
        
        hash = rollHash(hash, oldChar, newChar);
        
        Substring sub;
        sub.recordId = record.id;
        sub.startPos = i;
        sub.text = content32.substr(i, windowSize_);
        sub.hashValue = hash;
        substrings.push_back(sub);
    }
    
    LOG_DEBUG("病历 " + record.id + " 生成了 " + 
             std::to_string(substrings.size()) + " 个子串");
    
    return substrings;
}

} // namespace tcm
