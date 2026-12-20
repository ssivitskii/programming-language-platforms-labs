#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <thread>
#include <vector>

#ifdef __linux__
#include <pthread.h>
#include <sched.h>
#else
#include <pthread.h>
#endif

constexpr int MAX_THREADS = 8;

struct alignas(128) AdjacentCounters {
    std::atomic<std::uint64_t> counters[MAX_THREADS]{};
    std::atomic<std::uint64_t>& at(int i) { return counters[i]; }
};

template <std::size_t Padding>
struct alignas(128) PaddedCounters {
    struct alignas(Padding) PaddedCounter {
        std::atomic<std::uint64_t> value{0};
    };
    PaddedCounter counters[MAX_THREADS];
    std::atomic<std::uint64_t>& at(int i) { return counters[i].value; }
};

int current_cpu() {
#ifdef __linux__
    return sched_getcpu();
#else
    std::size_t cpu = 0;
    pthread_cpu_number_np(&cpu);
    return static_cast<int>(cpu);
#endif
}

void pin_to_allowed_cpu([[maybe_unused]] int index) {
#ifdef __linux__
    cpu_set_t allowed;
    sched_getaffinity(0, sizeof(allowed), &allowed);
    for (int cpu = 0; cpu < CPU_SETSIZE; ++cpu) {
        if (CPU_ISSET(cpu, &allowed) && index-- == 0) {
            cpu_set_t one;
            CPU_ZERO(&one);
            CPU_SET(cpu, &one);
            if (pthread_setaffinity_np(pthread_self(), sizeof(one), &one) == 0) return;
            break;
        }
    }
    std::fputs("cannot pin thread: not enough allowed CPUs\n", stderr);
    std::exit(1);
#endif
}

template <typename Counters>
int run(const char* name, int threads, std::uint64_t iterations, int runs) {
    static Counters data;
    std::printf("%s: threads=%d iterations=%llu offsets:", name, threads,
                static_cast<unsigned long long>(iterations));
    for (int i = 0; i < threads; ++i) {
        std::printf(" %td", reinterpret_cast<char*>(&data.at(i)) - reinterpret_cast<char*>(&data));
    }
    std::puts("");

    std::vector<double> ms;
    for (int r = 0; r < runs; ++r) {
        std::atomic<int> ready{0};
        std::atomic<bool> go{false};
        std::vector<int> cpu_begin(threads), cpu_end(threads);
        std::vector<std::thread> workers;
        for (int i = 0; i < threads; ++i) {
            data.at(i) = 0;
            workers.emplace_back([&, i] {
                pin_to_allowed_cpu(i);
                auto& counter = data.at(i);
                ready.fetch_add(1);
                while (!go.load(std::memory_order_acquire)) {
                }
                const int begin = current_cpu();
                for (std::uint64_t k = 0; k < iterations; ++k) {
                    counter.fetch_add(1, std::memory_order_relaxed);
                }
                cpu_end[i] = current_cpu();
                cpu_begin[i] = begin;
            });
        }
        while (ready.load() != threads) std::this_thread::yield();
        const auto start = std::chrono::steady_clock::now();
        go.store(true, std::memory_order_release);
        for (auto& w : workers) w.join();
        const std::chrono::duration<double, std::milli> elapsed =
            std::chrono::steady_clock::now() - start;
        ms.push_back(elapsed.count());

        std::printf("  run %d: %8.1f ms, cpu begin->end:", r + 1, ms.back());
        for (int i = 0; i < threads; ++i) std::printf(" %d->%d", cpu_begin[i], cpu_end[i]);
        std::puts("");
        for (int i = 0; i < threads; ++i) {
            if (data.at(i) != iterations) {
                std::fprintf(stderr, "lost updates in counter %d\n", i);
                return 1;
            }
        }
    }
    std::sort(ms.begin(), ms.end());
    std::printf("  median %.1f ms | min %.1f ms\n", ms[ms.size() / 2], ms.front());
    return 0;
}

int main(int argc, char** argv) {
    const char* mode = argc > 1 ? argv[1] : "adjacent";
    const int threads = argc > 2 ? std::atoi(argv[2]) : 2;
    const std::uint64_t iterations = argc > 3 ? std::strtoull(argv[3], nullptr, 10) : 100'000'000;
    const int runs = argc > 4 ? std::atoi(argv[4]) : 5;
    if (threads >= 1 && threads <= MAX_THREADS && iterations > 0 && runs > 0) {
        if (!std::strcmp(mode, "adjacent"))
            return run<AdjacentCounters>(mode, threads, iterations, runs);
        if (!std::strcmp(mode, "padded64"))
            return run<PaddedCounters<64>>(mode, threads, iterations, runs);
        if (!std::strcmp(mode, "padded128"))
            return run<PaddedCounters<128>>(mode, threads, iterations, runs);
    }
    std::fprintf(stderr, "usage: %s adjacent|padded64|padded128 [1..%d threads] [iterations] [runs]\n",
                 argv[0], MAX_THREADS);
    return 2;
}
