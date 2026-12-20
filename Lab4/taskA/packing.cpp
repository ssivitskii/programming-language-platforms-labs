#include <cstddef>
#include <cstdint>
#include <cstdio>

struct Mixed {
    char a;
    int b;
    char c;
    double d;
    short e;
};

struct __attribute__((packed)) MixedPacked {
    char a;
    int b;
    char c;
    double d;
    short e;
};

struct MixedReordered {
    double d;
    int b;
    short e;
    char a;
    char c;
};

template <typename T>
void print_layout(const char* name) {
    std::printf("%-14s sizeof=%2zu alignof=%zu offsets: a=%zu b=%zu c=%zu d=%zu e=%zu\n",
                name, sizeof(T), alignof(T), offsetof(T, a), offsetof(T, b),
                offsetof(T, c), offsetof(T, d), offsetof(T, e));
}

int main() {
    print_layout<Mixed>("Mixed");
    print_layout<MixedPacked>("MixedPacked");
    print_layout<MixedReordered>("MixedReordered");
    std::printf("sum of field sizes = %zu\n",
                sizeof(char) + sizeof(int) + sizeof(char) + sizeof(double) + sizeof(short));

    alignas(16) MixedPacked packed{'a', 42, 'c', 3.5, 7};
    int* b_ptr = &packed.b;
    std::printf("address of packed.b %% alignof(int) = %zu\n",
                static_cast<std::size_t>(reinterpret_cast<std::uintptr_t>(b_ptr) % alignof(int)));
    std::printf("*b_ptr = %d\n", *b_ptr);
}
