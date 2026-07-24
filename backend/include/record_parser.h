/**
 * @file record_parser.h
 * @brief 病历解析模块 - 负责解析病历文件，提取病历ID和正文内容
 */
#ifndef RECORD_PARSER_H
#define RECORD_PARSER_H

#include "types.h"
#include <string>
#include <vector>

namespace tcm {

class RecordParser {
public:
    /**
     * @brief 从文件解析单个病历
     * @param filePath 病历文件路径
     * @return 解析后的病历信息
     */
    static MedicalRecord parseFromFile(const std::string& filePath);

    /**
     * @brief 从字符串解析病历
     * @param content 病历原始内容
     * @return 解析后的病历信息
     */
    static MedicalRecord parseFromString(const std::string& content);

    /**
     * @brief 从目录批量解析病历
     * @param dirPath 病历文件目录
     * @return 解析后的病历列表
     */
    static std::vector<MedicalRecord> parseFromDirectory(const std::string& dirPath);

    /**
     * @brief UTF-8字符串转UTF-32（支持中文字符处理）
     * @param utf8 UTF-8编码字符串
     * @return UTF-32编码字符串
     */
    static std::u32string utf8ToUtf32(const std::string& utf8);

    /**
     * @brief UTF-32字符串转UTF-8
     * @param utf32 UTF-32编码字符串
     * @return UTF-8编码字符串
     */
    static std::string utf32ToUtf8(const std::u32string& utf32);

    /**
     * @brief 获取UTF-8字符串的字符数（非字节数）
     * @param utf8 UTF-8编码字符串
     * @return 字符数
     */
    static size_t getCharCount(const std::string& utf8);

private:
    /**
     * @brief 提取病历ID
     * @param content 病历原始内容
     * @return 病历ID
     */
    static std::string extractRecordId(const std::string& content);

    /**
     * @brief 提取正文内容（从"主诉："开始）
     * @param content 病历原始内容
     * @return 正文内容
     */
    static std::string extractMainContent(const std::string& content);
};

} // namespace tcm

#endif // RECORD_PARSER_H
