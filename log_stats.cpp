#include "log_stats.hpp"

#include <array>
#include <charconv>
#include <cstdio>
#include <fstream>
#include <random>
#include <stdexcept>

namespace {

// Відрізає від s частину до розділювача sep і повертає її.
bool cut(std::string_view& s, std::string_view sep, std::string_view& part) {
    const auto pos = s.find(sep);
    if (pos == std::string_view::npos) return false;
    part = s.substr(0, pos);
    s.remove_prefix(pos + sep.size());
    return true;
}

bool toInt(std::string_view s, int& value) {
    const auto [end, err] = std::from_chars(s.data(), s.data() + s.size(), value);
    return err == std::errc{} && end == s.data() + s.size();
}

}  // namespace

// Формат: IP [час] "МЕТОД URL HTTP/1.1" код NNms
bool parseLine(std::string_view line, LogRecord& rec) {
    std::string_view time, method, protocol, code, ms;
    return cut(line, " [", rec.ip) && cut(line, "] \"", time) &&
           cut(line, " ", method) && cut(line, " ", rec.url) &&
           cut(line, "\" ", protocol) && cut(line, " ", code) &&
           cut(line, "ms", ms) && toInt(code, rec.status) && toInt(ms, rec.ms);
}

// Навмисно важка операція: хеш FNV-1a рядка і ще 300 раундів перемішування.
std::uint64_t heavyHash(std::string_view line) {
    std::uint64_t h = 14695981039346656037ull;
    for (unsigned char c : line) h = (h ^ c) * 1099511628211ull;
    for (int round = 0; round < 300; ++round) {
        h ^= h >> 29;
        h *= 0xbf58476d1ce4e5b9ull;
        h += static_cast<std::uint64_t>(round);
    }
    return h;
}

void LogStats::add(const std::string& line) {
    checksum += heavyHash(line);
    LogRecord rec;
    if (!parseLine(line, rec)) {
        ++badLines;
        return;
    }
    ++requests;
    if (rec.status >= 500 && rec.status < 600) ++errors5xx;
    totalMs += static_cast<std::uint64_t>(rec.ms);
    ++byIp[std::string(rec.ip)];
    ++byUrl[std::string(rec.url)];
}

void LogStats::merge(const LogStats& other) {
    requests += other.requests;
    errors5xx += other.errors5xx;
    totalMs += other.totalMs;
    checksum += other.checksum;
    badLines += other.badLines;
    for (const auto& [ip, n] : other.byIp) byIp[ip] += n;
    for (const auto& [url, n] : other.byUrl) byUrl[url] += n;
}

LogStats mapBatch(const Batch& batch) {
    LogStats local;  // власна статистика потоку, спільних даних немає
    for (const auto& line : batch) local.add(line);
    return local;
}

void generateLog(const std::string& path, std::size_t rows) {
    struct Route { const char* method; const char* url; };
    static constexpr std::array<Route, 9> routes{{
        {"GET", "/api/v1/products"}, {"GET", "/api/v1/cart"},
        {"GET", "/api/v1/search?q=laptop"}, {"GET", "/api/v1/recommendations"},
        {"POST", "/api/v1/login"}, {"POST", "/api/v1/orders"},
        {"POST", "/api/v1/payments"}, {"PUT", "/api/v1/profile"},
        {"DELETE", "/api/v1/orders/842"}}};
    static constexpr std::array<int, 8> codes{200, 201, 401, 404, 500, 502, 503, 504};

    std::ofstream out(path);
    if (!out) throw std::runtime_error("не вдалося створити " + path);

    std::mt19937 rng(23);  // сталий seed: файл щоразу однаковий
    std::discrete_distribution<int> code({70, 8, 4, 8, 4, 2, 3, 1});
    std::uniform_int_distribution<int> route(0, routes.size() - 1);
    std::uniform_int_distribution<int> fast(5, 180), slow(250, 900);

    // 60 клієнтів, причому активність у них різна
    std::vector<std::string> ips;
    std::vector<double> weight;
    std::uniform_int_distribution<int> octet(1, 254), activity(1, 20);
    for (int i = 0; i < 60; ++i) {
        const char* net = i % 3 == 0 ? "192.168.1." : i % 3 == 1 ? "10.0.0." : "172.16.4.";
        ips.push_back(net + std::to_string(octet(rng)));
        weight.push_back(activity(rng));
    }
    std::discrete_distribution<int> client(weight.begin(), weight.end());

    char buf[256];
    for (std::size_t i = 0; i < rows; ++i) {
        const auto sec = i / 10;  // приблизно 10 запитів за секунду
        const Route& r = routes[route(rng)];
        const int status = codes[code(rng)];
        const int ms = status >= 500 ? slow(rng) : fast(rng);
        std::snprintf(buf, sizeof buf,
                      "%s [2026-11-19T%02d:%02d:%02d] \"%s %s HTTP/1.1\" %d %dms\n",
                      ips[client(rng)].c_str(), int(sec / 3600 % 24),
                      int(sec / 60 % 60), int(sec % 60), r.method, r.url, status, ms);
        out << buf;
    }
}
