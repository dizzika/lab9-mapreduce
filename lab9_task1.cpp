// Лабораторна робота № 9, завдання 1. Перевірка SafeQueue і ThreadPool.
// Виконав: Чирва В. І., гр. КІ-23-2/9-80
#include "thread_pool.hpp"

#include <atomic>
#include <chrono>
#include <iostream>
#include <latch>
#include <string>

using namespace std::chrono_literals;

int divide(int a, int b) {
    if (b == 0) throw std::invalid_argument("ділення на нуль у робочому потоці");
    return a / b;
}

// Звичайні задачі, задача з винятком і відмова зупиненого пулу.
bool testFuturesAndExceptions() {
    std::cout << "--- Тест 1. Результати та винятки ---\n";
    ThreadPool pool;
    std::cout << "Робочих потоків у пулі: " << pool.threads() << '\n';

    auto quotient = pool.enqueue(divide, 84, 4);
    auto text = pool.enqueue([](std::string s, int n) {
        std::string out;
        while (n-- > 0) out += s;
        return out;
    }, std::string("ab"), 3);
    auto broken = pool.enqueue(divide, 1, 0);

    bool ok = true;
    const int q = quotient.get();
    const std::string t = text.get();
    std::cout << "divide(84, 4) = " << q << "\nповтор рядка  = " << t << '\n';
    ok &= (q == 21 && t == "ababab");

    // Після зупинки пулу результати (і винятки) лишаються у future.
    pool.shutdown();
    try {
        broken.get();
        ok = false;
    } catch (const std::invalid_argument& e) {
        std::cout << "Виняток дійшов до main: " << e.what() << '\n';
    }

    try {
        pool.enqueue(divide, 1, 1);
        ok = false;
    } catch (const std::runtime_error& e) {
        std::cout << "Задачу відхилено: " << e.what() << '\n';
    }
    return ok;
}

// Пул зупиняється, коли майже всі задачі ще стоять у черзі.
bool testGracefulShutdown() {
    std::cout << "\n--- Тест 2. Плавна зупинка ---\n";
    constexpr int kJobs = 200;
    std::atomic<int> done{0};
    ThreadPool pool(4);
    for (int i = 0; i < kJobs; ++i)
        pool.enqueue([&done] {
            std::this_thread::sleep_for(1ms);
            ++done;
        });
    const int before = done;
    pool.shutdown();
    std::cout << "Виконано до зупинки:    " << before << " з " << kJobs
              << "\nВиконано після зупинки: " << done << " з " << kJobs << '\n';
    return done == kJobs;
}

// 4 генератори стартують одночасно і без пауз додають по 2500 задач.
bool testStress() {
    std::cout << "\n--- Тест 3. Навантаження ---\n";
    constexpr int kProducers = 4, kPerProducer = 2500;
    constexpr int kTotal = kProducers * kPerProducer;
    std::atomic<int> done{0};
    ThreadPool pool;
    std::latch start(kProducers);

    std::vector<std::thread> producers;
    for (int p = 0; p < kProducers; ++p)
        producers.emplace_back([&] {
            start.arrive_and_wait();
            for (int i = 0; i < kPerProducer; ++i)
                pool.enqueue([&done] {
                    done.fetch_add(1, std::memory_order_relaxed);
                });
        });
    for (auto& p : producers) p.join();
    pool.shutdown();

    std::cout << "Додано задач:   " << kTotal << "\nВиконано задач: " << done
              << '\n';
    return done == kTotal;
}

int main() {
    const bool ok1 = testFuturesAndExceptions();
    const bool ok2 = testGracefulShutdown();
    const bool ok3 = testStress();
    auto mark = [](bool ok) { return ok ? "пройдено" : "ПОМИЛКА"; };
    std::cout << "\nПідсумок: тест 1 - " << mark(ok1) << ", тест 2 - "
              << mark(ok2) << ", тест 3 - " << mark(ok3) << '\n';
    return ok1 && ok2 && ok3 ? 0 : 1;
}
