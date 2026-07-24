/**
 * @file test_dedup.cpp
 * @brief 查重核心逻辑单元测试：覆盖来源串台/丢源、片段合并、汇总来源、窗口边界
 */
#include "types.h"
#include "record_parser.h"
#include "hash_calculator.h"
#include "duplicate_detector.h"
#include "report_generator.h"
#include "logger.h"

#include <iostream>
#include <string>
#include <vector>
#include <set>
#include <sstream>
#include <cassert>
#include <cmath>

using namespace tcm;

static int g_failed = 0;
static int g_passed = 0;

#define CHECK(cond)                                                            \
    do {                                                                       \
        if (cond) { ++g_passed; }                                              \
        else {                                                                 \
            ++g_failed;                                                        \
            std::cerr << "  FAIL [" << __FILE__ << ":" << __LINE__             \
                      << "] " << #cond << "\n";                                \
        }                                                                      \
    } while (0)

#define CHECK_EQ(a, b) CHECK((a) == (b))

static std::string makeRecord(const std::string& id, const std::string& body) {
    return "病历ID：" + id + "\n患者姓名：测试\n\n主诉：" + body + "\n";
}

// 把逗号分隔的来源字符串拆成集合
static std::set<std::string> splitSources(const std::string& s) {
    std::set<std::string> out;
    std::istringstream iss(s);
    std::string tok;
    while (std::getline(iss, tok, ',')) {
        size_t a = tok.find_first_not_of(" \t\r\n");
        size_t b = tok.find_last_not_of(" \t\r\n");
        if (a != std::string::npos) out.insert(tok.substr(a, b - a + 1));
    }
    return out;
}

// 从报告里取所有片段来源的并集
static std::set<std::string> allSources(const DuplicateReport& r) {
    std::set<std::string> out;
    for (const auto& f : r.fragments) {
        auto s = splitSources(f.sourceRecordId);
        out.insert(s.begin(), s.end());
    }
    return out;
}

static const DuplicateReport* findReport(const std::vector<DuplicateReport>& rs,
                                         const std::string& id) {
    for (const auto& r : rs) if (r.recordId == id) return &r;
    return nullptr;
}

// ============ 测试用例 ============

// 用例1：前缀ID导致来源丢失（核心bug回归）
// 较长ID "TCM20240010" 先加入哈希表，较短ID "TCM2024001" 后加入；
// 若用子串匹配去重，"TCM2024001" 是 "TCM20240010" 的前缀，会被误判已存在而丢弃。
static void test_prefix_id_source_not_lost() {
    std::cerr << "[test_prefix_id_source_not_lost]\n";
    const std::string block =
        "反复腰膝酸软伴畏寒肢冷两月余。患者自述两月前无明显诱因出现腰膝酸软不适，"
        "活动后加重，休息后稍缓解，伴有畏寒肢冷，下肢尤甚，神疲乏力，夜尿频多，"
        "每晚2-3次，纳可，寐安，二便调。舌质淡胖，边有齿痕，苔白滑，脉沉细无力。";

    DuplicateDetector det(20);
    det.addRecord(RecordParser::parseFromString(makeRecord("TCM20240010", block)));
    det.addRecord(RecordParser::parseFromString(makeRecord("TCM2024001", block)));
    det.addRecord(RecordParser::parseFromString(makeRecord("TCM20240999", block)));

    auto reports = det.detectAllDuplicates();
    const DuplicateReport* r = findReport(reports, "TCM20240999");
    CHECK(r != nullptr);
    auto srcs = allSources(*r);
    CHECK(srcs.count("TCM20240010") == 1);
    CHECK(srcs.count("TCM2024001") == 1); // 之前被错误丢弃
    CHECK_EQ(r->fragments.size(), 1u);
}

// 用例2：同一窗口命中多个来源，不能只保留第一个
static void test_multiple_sources_same_window() {
    std::cerr << "[test_multiple_sources_same_window]\n";
    const std::string shared = std::string(150, 'X');
    DuplicateDetector det(50);
    det.addRecord(RecordParser::parseFromString(makeRecord("S1", shared)));
    det.addRecord(RecordParser::parseFromString(makeRecord("S2", shared)));
    det.addRecord(RecordParser::parseFromString(makeRecord("S3", shared)));
    det.addRecord(RecordParser::parseFromString(makeRecord("C",  shared)));

    auto reports = det.detectAllDuplicates();
    const DuplicateReport* r = findReport(reports, "C");
    CHECK(r != nullptr);
    auto srcs = allSources(*r);
    CHECK_EQ(srcs.size(), 3u);
    CHECK(srcs.count("S1") && srcs.count("S2") && srcs.count("S3"));
}

// 用例3：片段合并后内容应等于病历中 [startPos, startPos+length) 的正文
static void test_merged_content_matches_span() {
    std::cerr << "[test_merged_content_matches_span]\n";
    const std::string head = std::string(120, 'A');
    const std::string tail = std::string(80, 'B');
    // 注意：parseFromString 会把正文从 "主诉：" 开始提取，因此共享区是 "主诉："+head
    const std::string shared = "主诉：" + head;
    // S 拥有 shared；C 拥有 shared+tail，shared 段重复
    DuplicateDetector det(30);
    det.addRecord(RecordParser::parseFromString(makeRecord("S", head)));
    det.addRecord(RecordParser::parseFromString(makeRecord("C", head + tail)));

    auto reports = det.detectAllDuplicates();
    const DuplicateReport* r = findReport(reports, "C");
    CHECK(r != nullptr);
    CHECK_EQ(r->fragments.size(), 1u);
    const auto& f = r->fragments[0];
    CHECK_EQ(f.startPos, 0u);
    std::u32string shared32 = RecordParser::utf8ToUtf32(shared);
    CHECK_EQ(f.length, shared32.length());
    CHECK_EQ(RecordParser::utf8ToUtf32(f.content).length(), f.length);
    CHECK(f.content == shared);
}

// 用例4：重复率 = 不重叠重复字符并集 / 总字符数
static void test_duplicate_rate_is_union_ratio() {
    std::cerr << "[test_duplicate_rate_is_union_ratio]\n";
    const std::string dup = std::string(100, 'A');
    const std::string uniq = std::string(100, 'B');
    DuplicateDetector det(25);
    det.addRecord(RecordParser::parseFromString(makeRecord("S", dup)));
    det.addRecord(RecordParser::parseFromString(makeRecord("C", dup + uniq)));
    auto reports = det.detectAllDuplicates();
    const DuplicateReport* r = findReport(reports, "C");
    CHECK(r != nullptr);
    // 正文为 "主诉：" + dup + uniq；重复区为 "主诉："+dup
    std::u32string expectedDup = RecordParser::utf8ToUtf32("主诉：" + dup);
    std::u32string total = RecordParser::utf8ToUtf32("主诉：" + dup + uniq);
    double expectedRate = (double)expectedDup.length() / (double)total.length();
    CHECK(std::fabs(r->duplicateRate - expectedRate) < 1e-9);
    // 重复字符数应为并集长度（不重复计算重叠）
    size_t dupChars = 0;
    for (auto& f : r->fragments) dupChars += f.length;
    CHECK_EQ(dupChars, expectedDup.length());
}

// 用例5：汇总报告中的来源列表要拆分逗号字符串，且去重
static void test_summary_sources_split_and_dedup() {
    std::cerr << "[test_summary_sources_split_and_dedup]\n";
    DuplicateReport r;
    r.recordId = "X";
    r.totalChars = 1000;
    r.duplicateRate = 0.25;
    // 模拟合并后的两个片段：一个来源 "A, B"，另一个来源 "B"，还有一个 "C"
    DuplicateFragment f1{0, 100, "A, B", "..."};
    DuplicateFragment f2{200, 100, "B", "..."};
    DuplicateFragment f3{500, 50, "C", "..."};
    r.fragments = {f1, f2, f3};

    std::string summary = ReportGenerator::generateSummaryReport({r});
    // 汇总报告里的 "重复来源:" 行必须包含 A、B、C 三个独立来源（拆分逗号字符串并去重）
    size_t pos = summary.find("重复来源:");
    CHECK(pos != std::string::npos);
    size_t lineEnd = summary.find('\n', pos);
    std::string srcLine = summary.substr(pos, lineEnd - pos);
    // 解析冒号后的内容为集合
    size_t colon = srcLine.find(':');
    std::set<std::string> got = splitSources(srcLine.substr(colon + 1));
    CHECK_EQ(got.size(), 3u);
    CHECK(got.count("A") && got.count("B") && got.count("C"));
}

// 用例6：窗口大小边界 - 0 会被归一化到 1，不崩溃；非数字字符串在 main 层拦截（这里只测核心）
static void test_window_size_boundaries() {
    std::cerr << "[test_window_size_boundaries]\n";
    // 窗口 0：HashCalculator 内部归一成 1，仍可工作，不产生无符号下溢
    HashCalculator hc(0);
    CHECK_EQ(hc.getWindowSize(), 1u);

    // 窗口 1：可以运行，结果合理
    {
        DuplicateDetector det(1);
        det.addRecord(RecordParser::parseFromString(makeRecord("S", std::string(50, 'A'))));
        det.addRecord(RecordParser::parseFromString(makeRecord("C", std::string(50, 'A'))));
        auto reports = det.detectAllDuplicates();
        const DuplicateReport* r = findReport(reports, "C");
        CHECK(r != nullptr);
        CHECK(r->fragments.size() >= 1);
        // 来源不能出现重复（同一来源不能被列多次）
        auto srcs = allSources(*r);
        CHECK_EQ(srcs.size(), 1u);
    }

    // 窗口大于正文：报告为 0 重复、无片段，不崩溃
    {
        DuplicateDetector det(5000);
        det.addRecord(RecordParser::parseFromString(makeRecord("S", "短文本")));
        det.addRecord(RecordParser::parseFromString(makeRecord("C", "短文本")));
        auto reports = det.detectAllDuplicates();
        for (const auto& r : reports) {
            CHECK_EQ(r.duplicateRate, 0.0);
            CHECK(r.fragments.empty());
        }
    }
}

// 用例7：合并片段不串号——来源不同的相邻片段应都列出，且内容对应各自区段
static void test_adjacent_fragments_different_sources() {
    std::cerr << "[test_adjacent_fragments_different_sources]\n";
    const std::string partA = std::string(120, 'A');
    const std::string partB = std::string(120, 'B');
    // S1 只有 partA，S2 只有 partB；C 同时包含 partA 和 partB
    // 以 30 为窗口，partA 段来自 S1，partB 段来自 S2
    DuplicateDetector det(30);
    det.addRecord(RecordParser::parseFromString(makeRecord("S1", partA)));
    det.addRecord(RecordParser::parseFromString(makeRecord("S2", partB)));
    det.addRecord(RecordParser::parseFromString(
        makeRecord("C", partA + partB)));

    auto reports = det.detectAllDuplicates();
    const DuplicateReport* r = findReport(reports, "C");
    CHECK(r != nullptr);
    // 应有两个片段：A段（来源S1）和 B段（来源S2）
    CHECK_EQ(r->fragments.size(), 2u);
    if (r->fragments.size() == 2) {
        auto s0 = splitSources(r->fragments[0].sourceRecordId);
        auto s1 = splitSources(r->fragments[1].sourceRecordId);
        CHECK(s0.count("S1") && !s0.count("S2"));
        CHECK(s1.count("S2") && !s1.count("S1"));
    }
}

// 用例8：JSON 输出中的 sourceRecordId 与 console/summary 一致
static void test_json_sources_consistent() {
    std::cerr << "[test_json_sources_consistent]\n";
    DuplicateDetector det(30);
    det.addRecord(RecordParser::parseFromString(makeRecord("S1", std::string(80, 'A'))));
    det.addRecord(RecordParser::parseFromString(makeRecord("S2", std::string(80, 'A'))));
    det.addRecord(RecordParser::parseFromString(makeRecord("C", std::string(80, 'A'))));
    auto reports = det.detectAllDuplicates();
    std::string json = ReportGenerator::generateJsonSummary(reports);
    // JSON 应能包含两个来源 ID
    CHECK(json.find("S1") != std::string::npos);
    CHECK(json.find("S2") != std::string::npos);
    // 不应出现非法的裸重复来源字符串
    CHECK(json.find("S1, S1") == std::string::npos);
}

int main() {
    Logger::getInstance().setEnabled(false);

    test_prefix_id_source_not_lost();
    test_multiple_sources_same_window();
    test_merged_content_matches_span();
    test_duplicate_rate_is_union_ratio();
    test_summary_sources_split_and_dedup();
    test_window_size_boundaries();
    test_adjacent_fragments_different_sources();
    test_json_sources_consistent();

    std::cerr << "\n==== 测试结果: " << g_passed << " 通过, "
              << g_failed << " 失败 ====\n";
    return g_failed == 0 ? 0 : 1;
}
