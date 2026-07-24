/**
 * @file record_parser.cpp
 * @brief 病历解析模块实现
 */
#include "record_parser.h"
#include "logger.h"
#include <fstream>
#include <sstream>
#include <dirent.h>
#include <sys/stat.h>
#include <algorithm>
#include <cstring>

namespace tcm {

MedicalRecord RecordParser::parseFromFile(const std::string& filePath) {
    MedicalRecord record;
    
    std::ifstream file(filePath, std::ios::binary);
    if (!file.is_open()) {
        LOG_ERROR("无法打开病历文件: " + filePath);
        return record;
    }
    
    std::stringstream buffer;
    buffer << file.rdbuf();
    std::string content = buffer.str();
    file.close();
    
    if (content.empty()) {
        LOG_WARNING("病历文件为空: " + filePath);
        return record;
    }
    
    record = parseFromString(content);
    LOG_INFO("成功解析病历文件: " + filePath + ", ID: " + record.id);
    
    return record;
}

MedicalRecord RecordParser::parseFromString(const std::string& content) {
    MedicalRecord record;
    record.rawContent = content;
    record.id = extractRecordId(content);
    record.content = extractMainContent(content);
    
    if (record.id.empty()) {
        LOG_WARNING("未能提取病历ID");
    }
    if (record.content.empty()) {
        LOG_WARNING("未能提取病历正文内容");
    }
    
    return record;
}

std::vector<MedicalRecord> RecordParser::parseFromDirectory(const std::string& dirPath) {
    std::vector<MedicalRecord> records;
    
    DIR* dir = opendir(dirPath.c_str());
    if (dir == nullptr) {
        LOG_ERROR("无法打开目录: " + dirPath);
        return records;
    }
    
    struct dirent* entry;
    while ((entry = readdir(dir)) != nullptr) {
        std::string fileName = entry->d_name;
        
        // 跳过隐藏文件和目录
        if (fileName[0] == '.') continue;
        
        std::string fullPath = dirPath + "/" + fileName;
        
        struct stat statBuf;
        if (stat(fullPath.c_str(), &statBuf) == 0 && S_ISREG(statBuf.st_mode)) {
            // 只处理.txt文件
            if (fileName.length() > 4 && 
                fileName.substr(fileName.length() - 4) == ".txt") {
                MedicalRecord record = parseFromFile(fullPath);
                if (!record.id.empty() && !record.content.empty()) {
                    records.push_back(record);
                }
            }
        }
    }
    
    closedir(dir);
    LOG_INFO("从目录 " + dirPath + " 解析了 " + std::to_string(records.size()) + " 份病历");
    
    return records;
}

std::string RecordParser::extractRecordId(const std::string& content) {
    // 查找"病历ID："或"病历号："或"ID："
    std::vector<std::string> patterns = {
        "病历ID：", "病历ID:", "病历号：", "病历号:", 
        "ID：", "ID:", "编号：", "编号:"
    };
    
    for (const auto& pattern : patterns) {
        size_t pos = content.find(pattern);
        if (pos != std::string::npos) {
            size_t start = pos + pattern.length();
            size_t end = start;
            
            // 查找ID结束位置（换行或空格）
            while (end < content.length()) {
                char c = content[end];
                if (c == '\n' || c == '\r' || c == ' ' || c == '\t') {
                    break;
                }
                end++;
            }
            
            std::string id = content.substr(start, end - start);
            // 去除首尾空白
            size_t first = id.find_first_not_of(" \t\r\n");
            if (first != std::string::npos) {
                size_t last = id.find_last_not_of(" \t\r\n");
                return id.substr(first, last - first + 1);
            }
        }
    }
    
    return "";
}

std::string RecordParser::extractMainContent(const std::string& content) {
    // 从"主诉："开始提取正文
    std::vector<std::string> patterns = {"主诉：", "主诉:"};
    
    for (const auto& pattern : patterns) {
        size_t pos = content.find(pattern);
        if (pos != std::string::npos) {
            std::string mainContent = content.substr(pos);
            // 去除首尾空白
            size_t first = mainContent.find_first_not_of(" \t\r\n");
            if (first != std::string::npos) {
                size_t last = mainContent.find_last_not_of(" \t\r\n");
                return mainContent.substr(first, last - first + 1);
            }
            return mainContent;
        }
    }
    
    return "";
}

std::u32string RecordParser::utf8ToUtf32(const std::string& utf8) {
    std::u32string result;
    size_t i = 0;
    
    while (i < utf8.length()) {
        char32_t codepoint = 0;
        unsigned char c = static_cast<unsigned char>(utf8[i]);
        
        if ((c & 0x80) == 0) {
            // 单字节 ASCII
            codepoint = c;
            i += 1;
        } else if ((c & 0xE0) == 0xC0) {
            // 双字节
            if (i + 1 >= utf8.length()) break;
            codepoint = (c & 0x1F) << 6;
            codepoint |= (static_cast<unsigned char>(utf8[i + 1]) & 0x3F);
            i += 2;
        } else if ((c & 0xF0) == 0xE0) {
            // 三字节（常见中文）
            if (i + 2 >= utf8.length()) break;
            codepoint = (c & 0x0F) << 12;
            codepoint |= (static_cast<unsigned char>(utf8[i + 1]) & 0x3F) << 6;
            codepoint |= (static_cast<unsigned char>(utf8[i + 2]) & 0x3F);
            i += 3;
        } else if ((c & 0xF8) == 0xF0) {
            // 四字节
            if (i + 3 >= utf8.length()) break;
            codepoint = (c & 0x07) << 18;
            codepoint |= (static_cast<unsigned char>(utf8[i + 1]) & 0x3F) << 12;
            codepoint |= (static_cast<unsigned char>(utf8[i + 2]) & 0x3F) << 6;
            codepoint |= (static_cast<unsigned char>(utf8[i + 3]) & 0x3F);
            i += 4;
        } else {
            // 无效字节，跳过
            i += 1;
            continue;
        }
        
        result.push_back(codepoint);
    }
    
    return result;
}

std::string RecordParser::utf32ToUtf8(const std::u32string& utf32) {
    std::string result;
    
    for (char32_t codepoint : utf32) {
        if (codepoint < 0x80) {
            result.push_back(static_cast<char>(codepoint));
        } else if (codepoint < 0x800) {
            result.push_back(static_cast<char>(0xC0 | (codepoint >> 6)));
            result.push_back(static_cast<char>(0x80 | (codepoint & 0x3F)));
        } else if (codepoint < 0x10000) {
            result.push_back(static_cast<char>(0xE0 | (codepoint >> 12)));
            result.push_back(static_cast<char>(0x80 | ((codepoint >> 6) & 0x3F)));
            result.push_back(static_cast<char>(0x80 | (codepoint & 0x3F)));
        } else {
            result.push_back(static_cast<char>(0xF0 | (codepoint >> 18)));
            result.push_back(static_cast<char>(0x80 | ((codepoint >> 12) & 0x3F)));
            result.push_back(static_cast<char>(0x80 | ((codepoint >> 6) & 0x3F)));
            result.push_back(static_cast<char>(0x80 | (codepoint & 0x3F)));
        }
    }
    
    return result;
}

size_t RecordParser::getCharCount(const std::string& utf8) {
    return utf8ToUtf32(utf8).length();
}

} // namespace tcm
