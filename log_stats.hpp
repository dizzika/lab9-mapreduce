#pragma once
#include <cstdint>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

using Batch = std::vector<std::string>;
using Counter = std::unordered_map<std::string, std::uint64_t>;

// Поля одного рядка логу, потрібні для статистики.
struct LogRecord {
    std::string_view ip;
    std::string_view url;
    int status = 0;
    int ms = 0;
};

// Статистика одного батча або всього файлу.
struct LogStats {
    std::uint64_t requests = 0;
    std::uint64_t errors5xx = 0;
    std::uint64_t totalMs = 0;
    std::uint64_t checksum = 0;
    std::uint64_t badLines = 0;
    Counter byIp;
    Counter byUrl;

    void add(const std::string& line);     // врахувати один рядок
    void merge(const LogStats& other);     // додати чужий результат
    bool operator==(const LogStats&) const = default;
};

bool parseLine(std::string_view line, LogRecord& rec);
std::uint64_t heavyHash(std::string_view line);
LogStats mapBatch(const Batch& batch);                        // фаза Map
void generateLog(const std::string& path, std::size_t rows);  // файл логів
