#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <vector>

struct Particle {
    float x, y, z;
    float vx, vy, vz;
    std::uint32_t color;
};
static_assert(sizeof(Particle) == 28);

struct Particles {
    std::vector<float> x, y, z, vx, vy, vz;
    std::vector<std::uint32_t> color;

    explicit Particles(std::size_t n) : x(n), y(n), z(n), vx(n), vy(n), vz(n), color(n) {}
};

__attribute__((noinline)) void step_aos(Particle* p, std::size_t n) {
    for (std::size_t i = 0; i < n; ++i) {
        p[i].x += p[i].vx;
        p[i].y += p[i].vy;
        p[i].z += p[i].vz;
    }
}

__attribute__((noinline)) void step_soa(float* __restrict x, float* __restrict y,
                                        float* __restrict z, const float* __restrict vx,
                                        const float* __restrict vy, const float* __restrict vz,
                                        std::size_t n) {
    for (std::size_t i = 0; i < n; ++i) {
        x[i] += vx[i];
        y[i] += vy[i];
        z[i] += vz[i];
    }
}

template <typename F>
double measure_ms(F&& f) {
    const auto start = std::chrono::steady_clock::now();
    f();
    const std::chrono::duration<double, std::milli> elapsed =
        std::chrono::steady_clock::now() - start;
    return elapsed.count();
}

double report(const char* name, std::vector<double> ms) {
    std::printf("%s runs, ms:", name);
    for (double t : ms) std::printf(" %.2f", t);
    std::sort(ms.begin(), ms.end());
    const double median = ms[ms.size() / 2];
    std::printf(" | median %.2f | min %.2f\n", median, ms.front());
    return median;
}

int main(int argc, char** argv) {
    const std::size_t n = argc > 1 ? std::strtoull(argv[1], nullptr, 10) : 10'000'000;
    const int runs = argc > 2 ? std::atoi(argv[2]) : 5;
    if (n == 0 || runs < 1) {
        std::fprintf(stderr, "usage: %s [particles > 0] [runs > 0]\n", argv[0]);
        return 2;
    }

    std::vector<Particle> aos(n);
    Particles soa(n);
    for (std::size_t i = 0; i < n; ++i) {
        const float v = static_cast<float>(i % 1024);
        aos[i] = {v, v + 1, v + 2, 1.0f, 2.0f, 3.0f, static_cast<std::uint32_t>(i)};
        soa.x[i] = v;
        soa.y[i] = v + 1;
        soa.z[i] = v + 2;
        soa.vx[i] = 1.0f;
        soa.vy[i] = 2.0f;
        soa.vz[i] = 3.0f;
        soa.color[i] = static_cast<std::uint32_t>(i);
    }

    const auto run_aos = [&] { step_aos(aos.data(), n); };
    const auto run_soa = [&] {
        step_soa(soa.x.data(), soa.y.data(), soa.z.data(), soa.vx.data(), soa.vy.data(),
                 soa.vz.data(), n);
    };

    run_aos();
    run_soa();
    std::vector<double> aos_ms, soa_ms;
    for (int r = 0; r < runs; ++r) {
        aos_ms.push_back(measure_ms(run_aos));
        soa_ms.push_back(measure_ms(run_soa));
    }

    std::printf("particles=%zu, AoS=%zu MB, SoA hot arrays=%zu MB\n", n,
                n * sizeof(Particle) / 1'000'000, n * 6 * sizeof(float) / 1'000'000);
    const double aos_median = report("AoS", aos_ms);
    const double soa_median = report("SoA", soa_ms);
    std::printf("speedup SoA vs AoS (median) = %.2f\n", aos_median / soa_median);

    for (std::size_t i = 0; i < n; ++i) {
        if (aos[i].x != soa.x[i] || aos[i].y != soa.y[i] || aos[i].z != soa.z[i]) {
            std::fprintf(stderr, "AoS and SoA results differ at %zu\n", i);
            return 1;
        }
    }
    std::puts("AoS and SoA results are identical");
}
