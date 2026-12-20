#include <cstdio>
#include <random>
#include <set>
#include <string>

#include "check.hpp"
#include "mark_sweep.hpp"

using namespace mark_sweep;

static std::set<Object*> reachable_from_roots() {
    std::set<Object*> reachable;
    for (Object* root : roots) {
        if (root != nullptr) reachable.insert(root);
    }
    for (bool changed = true; changed;) {
        changed = false;
        for (Object* object : std::set<Object*>(reachable)) {
            for (Object* child : object->children) {
                if (child != nullptr && reachable.insert(child).second) {
                    changed = true;
                }
            }
        }
    }
    return reachable;
}

static std::set<Object*> heap_set() { return {heap.begin(), heap.end()}; }

static void print_heap(const char* title) {
    std::printf("%s", title);
    for (Object* object : heap) std::printf(" %s", object->name.c_str());
    std::printf("\n");
}

static std::size_t checked_collect() {
    const std::set<Object*> expected = reachable_from_roots();
    const std::size_t before = heap.size();
    const std::size_t freed = collect();

    CHECK(heap_set() == expected);
    CHECK(freed == before - expected.size());
    for (Object* object : heap) {
        CHECK(!object->marked);
        for (Object* child : object->children) {
            CHECK(child == nullptr || expected.count(child) == 1);
        }
    }
    return freed;
}

static void clear_heap() {
    roots.clear();
    checked_collect();
    CHECK(heap.empty());
}

static void test_graph() {
    Object* a = allocate("A");
    Object* b = allocate("B");
    Object* c = allocate("C");
    Object* d = allocate("D");
    Object* e = allocate("E");
    Object* x = allocate("X");
    Object* y = allocate("Y");
    Object* z = allocate("Z");

    a->children = {b, nullptr, d};
    b->children = {c};
    c->children = {a, d};
    e->children = {e};
    x->children = {y};
    y->children = {x};
    z->children = {a};
    roots = {a, e, a, nullptr};

    print_heap("heap before:");
    CHECK(mark() == 5);
    CHECK(sweep() == 3);
    print_heap("heap after: ");
    CHECK(heap_set() == (std::set<Object*>{a, b, c, d, e}));

    CHECK(checked_collect() == 0);

    roots = {e};
    CHECK(checked_collect() == 4);
    print_heap("A unrooted: ");
    clear_heap();
    std::printf("[ok] cycles, shared objects, null references\n");
}

static void test_long_chain() {
    const int length = 1000000;
    Object* previous = allocate("head");
    roots = {previous};
    for (int i = 1; i < length; ++i) {
        Object* next = allocate("");
        previous->children = {next};
        previous = next;
    }
    CHECK(collect() == 0);
    CHECK(heap.size() == static_cast<std::size_t>(length));
    roots.clear();
    CHECK(collect() == static_cast<std::size_t>(length));
    std::printf("[ok] chain of %d objects without recursion\n", length);
}

static void test_random_graphs() {
    std::mt19937 random(5);
    const int rounds = 500;
    for (int round = 0; round < rounds; ++round) {
        const unsigned count = 1 + random() % 40;
        for (unsigned i = 0; i < count; ++i) allocate(std::to_string(i));
        for (Object* object : heap) {
            for (unsigned i = random() % 4; i > 0; --i) {
                object->children.push_back(
                    random() % 5 == 0 ? nullptr : heap[random() % heap.size()]);
            }
        }
        roots.clear();
        for (unsigned i = random() % 4; i > 0; --i) {
            roots.push_back(heap[random() % heap.size()]);
        }
        checked_collect();
    }
    clear_heap();
    std::printf("[ok] %d random graphs: survivors == reachable\n", rounds);
}

int main() {
    std::printf("=== Stage 1. Mark-and-Sweep ===\n");
    test_graph();
    test_long_chain();
    test_random_graphs();
    std::printf("MARK-AND-SWEEP: ALL TESTS PASSED\n");
}
