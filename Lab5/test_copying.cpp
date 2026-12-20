#include <cstdio>
#include <map>
#include <random>
#include <set>
#include <string>
#include <vector>

#include "check.hpp"
#include "copying.hpp"

using namespace copying;

using Graph = std::map<std::size_t, std::vector<long>>;

static long id_of(const Object* object) {
    return object == nullptr ? -1 : static_cast<long>(object->id);
}

static Graph snapshot(const Heap& heap) {
    Graph graph;
    std::vector<Object*> pending(heap.roots);
    while (!pending.empty()) {
        Object* object = pending.back();
        pending.pop_back();
        if (object == nullptr || graph.count(object->id) == 1) continue;
        std::vector<long>& children = graph[object->id];
        for (std::size_t i = 0; i < object->child_count; ++i) {
            children.push_back(id_of(object->children()[i]));
            pending.push_back(object->children()[i]);
        }
    }
    return graph;
}

static std::vector<long> root_ids(const Heap& heap) {
    std::vector<long> ids;
    for (Object* root : heap.roots) ids.push_back(id_of(root));
    return ids;
}

static void checked_collect(Heap& heap) {
    const Graph graph = snapshot(heap);
    const std::vector<long> roots = root_ids(heap);
    heap.collect();
    CHECK(snapshot(heap) == graph);
    CHECK(root_ids(heap) == roots);

    const std::vector<Object*> objects = heap.objects();
    const std::set<Object*> addresses(objects.begin(), objects.end());
    CHECK(objects.size() == graph.size());
    for (Object* root : heap.roots) {
        CHECK(root == nullptr || addresses.count(root) == 1);
    }
    for (Object* object : objects) {
        CHECK(graph.count(object->id) == 1);
        CHECK(object->forwarding == nullptr);
        for (std::size_t i = 0; i < object->child_count; ++i) {
            Object* child = object->children()[i];
            CHECK(child == nullptr || addresses.count(child) == 1);
        }
    }
}

static void print_heap(const char* title, const Heap& heap) {
    std::printf("%s used=%zu bytes, objects:", title, heap.used());
    for (Object* object : heap.objects()) std::printf(" %zu", object->id);
    std::printf("\n");
}

static void test_graph() {
    Heap heap(1024);
    Object* a = heap.allocate(1, 3);
    Object* garbage = heap.allocate(100, 1);
    Object* b = heap.allocate(2, 1);
    Object* c = heap.allocate(3, 2);
    Object* d = heap.allocate(4, 0);
    CHECK(reinterpret_cast<std::byte*>(garbage) ==
          reinterpret_cast<std::byte*>(a) + a->size());

    a->children()[0] = b;
    a->children()[2] = d;
    b->children()[0] = c;
    c->children()[0] = a;
    c->children()[1] = d;
    garbage->children()[0] = a;
    heap.roots = {a, a, nullptr};

    print_heap("before:", heap);
    checked_collect(heap);
    print_heap("after: ", heap);

    Object* moved = heap.roots[0];
    CHECK(moved != a);
    CHECK(a->forwarding == moved);
    CHECK(heap.roots[1] == moved);
    CHECK(heap.objects().size() == 4);
    Object* moved_c = moved->children()[0]->children()[0];
    CHECK(moved_c->children()[0] == moved);
    CHECK(moved_c->children()[1] == moved->children()[2]);

    std::byte* expected = reinterpret_cast<std::byte*>(heap.objects().front()) + heap.used();
    CHECK(reinterpret_cast<std::byte*>(heap.allocate(5, 0)) == expected);

    heap.roots.clear();
    checked_collect(heap);
    CHECK(heap.used() == 0);
    std::printf("[ok] cycles, shared objects, forwarding pointers, bump allocation\n");
}

static void test_automatic_collection() {
    Heap heap(1024);
    heap.roots = {heap.allocate(0, 1)};
    for (std::size_t id = 1; id <= 10000; ++id) heap.allocate(id, 1);
    CHECK(heap.roots[0]->id == 0);
    CHECK(heap.used() <= 1024);
    std::printf("[ok] 10000 temporary objects fit into a 1024-byte space\n");
}

template <class Action>
static void expect_out_of_memory(const std::string& expected, Action action) {
    try {
        action();
    } catch (const OutOfMemory& error) {
        std::printf("expected error: %s\n", error.what());
        CHECK(expected == error.what());
        return;
    }
    CHECK(!"OutOfMemory was not thrown");
}

static void test_out_of_memory() {
    const std::size_t size = Object::size_for(0);

    Heap full(4 * size);
    for (std::size_t id = 0; id < 4; ++id) full.roots.push_back(full.allocate(id, 0));
    CHECK(full.available() == 0);
    checked_collect(full);
    expect_out_of_memory("allocation failed: from-space is full of live objects",
                         [&] { full.allocate(4, 0); });
    CHECK(snapshot(full).size() == 4);

    Heap small(4 * size);
    for (std::size_t id = 0; id < 4; ++id) small.roots.push_back(small.allocate(id, 0));
    small.to_space_capacity = 4 * size - 1;
    expect_out_of_memory("collection failed: survivors do not fit into to-space",
                         [&] { small.collect(); });
    std::printf("[ok] capacity checks\n");
}

static void test_random_graphs() {
    std::mt19937 random(5);
    const int rounds = 500;
    for (int round = 0; round < rounds; ++round) {
        Heap heap(8192);
        std::vector<Object*> objects;
        const std::size_t count = 1 + random() % 40;
        for (std::size_t id = 0; id < count; ++id) {
            objects.push_back(heap.allocate(id, random() % 4));
        }
        for (int collection = 0; collection < 3; ++collection) {
            for (Object* object : objects) {
                for (std::size_t i = 0; i < object->child_count; ++i) {
                    object->children()[i] =
                        random() % 5 == 0 ? nullptr : objects[random() % objects.size()];
                }
            }
            heap.roots.clear();
            for (unsigned i = 1 + random() % 3; i > 0; --i) {
                heap.roots.push_back(objects[random() % objects.size()]);
            }
            checked_collect(heap);
            objects = heap.objects();
        }
    }
    std::printf("[ok] %d random graphs are isomorphic after copying\n", rounds);
}

int main() {
    std::printf("=== Stage 2. Copying GC (Cheney) ===\n");
    test_graph();
    test_automatic_collection();
    test_out_of_memory();
    test_random_graphs();
    std::printf("COPYING GC: ALL TESTS PASSED\n");
}
