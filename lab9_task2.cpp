// Лабораторна робота № 9, завдання 2. Аналіз логів за патерном MapReduce.
// Виконав: Чирва В. І., гр. КІ-23-2/9-80
#include "log_stats.hpp"
#include "thread_pool.hpp"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <fstream>
#include <iostream>

constexpr std::size_t kRows = 500'000;
constexpr std::size_t kBatchSize = 5'000;
constexpr int kRepeats = 3;  // беремо найкращий час із трьох запусків
const std::string kFile = "access.log";

// Читає файл порціями і кожен батч передає у handler.
template <class Handler>
void readBatches(const std::string& path, Handler handler) {
    std::ifstream in(path);
    if (!in) throw std::runtime_error("не вдалося відкрити " + path);
    Batch batch;
    batch.reserve(kBatchSize);
    for (std::string line; std::getline(in, line);) {
        batch.push_back(std::move(line));
        if (batch.size() == kBatchSize) {
            handler(std::move(batch));
            batch = Batch();
            batch.reserve(kBatchSize);
        }
    }
    if (!batch.empty()) handler(std::move(batch));
}

// Еталон: усе в одному потоці, без пулу.
LogStats runSingle() {
    LogStats total;
    readBatches(kFile, [&](Batch batch) {
        for (const auto& line : batch) total.add(line);
    });
    return total;
}

LogStats runMapReduce(unsigned threads) {
    ThreadPool pool(threads);
    std::vector<std::future<LogStats>> parts;
    // Map: головний потік лише читає файл, батчі рахує пул
    readBatches(kFile, [&](Batch batch) {
        parts.push_back(pool.enqueue(mapBatch, std::move(batch)));
    });
    // Reduce: збираємо часткові результати в один
    LogStats total;
    for (auto& part : parts) total.merge(part.get());
    return total;
}

template <class Run>
double bestTimeMs(Run run, LogStats& result) {
    using Clock = std::chrono::steady_clock;
    double best = 0;
    for (int i = 0; i < kRepeats; ++i) {
        const auto t0 = Clock::now();
        result = run();
        const std::chrono::duration<double, std::milli> dt = Clock::now() - t0;
        if (i == 0 || dt.count() < best) best = dt.count();
    }
    return best;
}

void printSummary(const LogStats& s) {
    std::vector<std::pair<std::string, std::uint64_t>> top(s.byIp.begin(), s.byIp.end());
    std::sort(top.begin(), top.end(), [](const auto& a, const auto& b) {
        return a.second != b.second ? a.second > b.second : a.first < b.first;
    });
    const double n = static_cast<double>(s.requests);
    std::printf("\n--- Аналітика за логами ---\n");
    std::printf("Запитів усього:      %llu\n", (unsigned long long)s.requests);
    std::printf("Пошкоджених рядків:  %llu\n", (unsigned long long)s.badLines);
    std::printf("Помилок 5xx:         %llu (%.2f %%)\n",
                (unsigned long long)s.errors5xx, 100.0 * s.errors5xx / n);
    std::printf("Середній час:        %.2f мс\n", s.totalMs / n);
    std::printf("Контрольна сума:     %016llx\n", (unsigned long long)s.checksum);
    std::printf("Різних IP / URL:     %zu / %zu\n", s.byIp.size(), s.byUrl.size());
    std::printf("Топ-3 IP-адреси:\n");
    for (std::size_t i = 0; i < std::min<std::size_t>(3, top.size()); ++i)
        std::printf("  %zu) %-15s %llu запитів\n", i + 1, top[i].first.c_str(),
                    (unsigned long long)top[i].second);
}

int main() try {
    std::printf("Логічних ядер: %u\n", std::thread::hardware_concurrency());
    std::printf("Створюю %s на %zu записів...\n", kFile.c_str(), kRows);
    generateLog(kFile, kRows);

    LogStats reference;
    std::printf("Рахую еталон в одному потоці...\n");
    const double t1 = bestTimeMs(runSingle, reference);

    struct Row { unsigned threads; double ms; bool same; };
    std::vector<Row> rows;
    for (unsigned n : {2u, 4u, 12u}) {
        std::printf("Рахую MapReduce, потоків: %u...\n", n);
        std::fflush(stdout);
        LogStats result;
        const double tn = bestTimeMs([n] { return runMapReduce(n); }, result);
        rows.push_back({n, tn, result == reference});
    }

    printSummary(reference);
    std::printf("\n--- Порівняння продуктивності ---\n");
    std::printf("Потоків |   Час, мс | S = T1/Tn | Дані\n");
    std::printf("--------+-----------+-----------+----------------\n");
    std::printf("%7d | %9.2f | %9.2f | еталон\n", 1, t1, 1.0);
    bool allSame = true;
    for (const auto& r : rows) {
        std::printf("%7u | %9.2f | %9.2f | %s\n", r.threads, r.ms, t1 / r.ms,
                    r.same ? "збігаються" : "ВІДРІЗНЯЮТЬСЯ");
        allSame &= r.same;
    }
    return allSame ? 0 : 1;
} catch (const std::exception& e) {
    std::cerr << "Помилка: " << e.what() << '\n';
    return 2;
}
