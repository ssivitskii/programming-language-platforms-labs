#include <algorithm>
#include <cstdio>
#include <map>
#include <random>
#include <set>
#include <string>
#include <vector>

#include "check.hpp"
#include "generational.hpp"

using namespace generational;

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

static void check_invariants(const Heap& heap) {
    const std::vector<Object*> young = heap.young_objects();
    const std::vector<Object*>& old = heap.old_objects();
    std::set<Object*> all(young.begin(), young.end());
    all.insert(old.begin(), old.end());
    CHECK(all.size() == young.size() + old.size());

    for (Object* root : heap.roots) CHECK(root == nullptr || all.count(root) == 1);
    for (Object* object : all) {
        CHECK(object->forwarding == nullptr && !object->marked);
        for (std::size_t i = 0; i < object->child_count; ++i) {
            Object* child = object->children()[i];
            CHECK(child == nullptr || all.count(child) == 1);
        }
    }

    const std::vector<Object*>& remembered = heap.remembered_set();
    const std::set<Object*> unique(remembered.begin(), remembered.end());
    CHECK(unique.size() == remembered.size());
    for (Object* object : remembered) CHECK(all.count(object) == 1 && object->old);
    for (Object* object : old) {
        CHECK(object->old);
        CHECK(!Heap::has_young_child(object) || unique.count(object) == 1);
    }
}

static void checked_gc(Heap& heap, void (Heap::*collect)()) {
    const Graph graph = snapshot(heap);
    (heap.*collect)();
    CHECK(snapshot(heap) == graph);
    check_invariants(heap);
    for (Object* object : heap.remembered_set()) CHECK(Heap::has_young_child(object));
}

static void minor(Heap& heap) { checked_gc(heap, &Heap::minor_gc); }
static void major(Heap& heap) { checked_gc(heap, &Heap::major_gc); }

static std::string ids(const std::vector<Object*>& objects) {
    std::set<std::size_t> sorted;
    for (Object* object : objects) sorted.insert(object->id);
    std::string text = "{";
    for (std::size_t id : sorted) text += (text.size() > 1 ? " " : "") + std::to_string(id);
    return text + "}";
}

static void expect_state(const Heap& heap, const char* step, const std::string& young,
                         const std::string& old, const std::string& remembered) {
    std::printf("  %-36s young=%-8s old=%-8s remembered=%s\n", step,
                ids(heap.young_objects()).c_str(), ids(heap.old_objects()).c_str(),
                ids(heap.remembered_set()).c_str());
    CHECK(ids(heap.young_objects()) == young);
    CHECK(ids(heap.old_objects()) == old);
    CHECK(ids(heap.remembered_set()) == remembered);
}

static void make_old_root(Heap& heap, std::size_t id, std::size_t child_count) {
    heap.roots = {heap.allocate(id, child_count)};
    minor(heap);
    minor(heap);
    CHECK(heap.roots[0]->old);
}

static void test_promotion() {
    std::printf("promotion, N = 2:\n");
    Heap heap(1024, 4096);
    heap.roots = {heap.allocate(1, 1)};
    heap.allocate(99, 0);
    expect_state(heap, "allocate 1 (root), 99 (garbage)", "{1 99}", "{}", "{}");
    minor(heap);
    expect_state(heap, "minor GC", "{1}", "{}", "{}");

    Object* child = heap.allocate(2, 0);
    heap.write(heap.roots[0], 0, child);
    expect_state(heap, "allocate 2, write 1 -> 2", "{1 2}", "{}", "{}");
    minor(heap);
    expect_state(heap, "minor GC: 1 promoted, 2 is young", "{2}", "{1}", "{1}");
    minor(heap);
    expect_state(heap, "minor GC: 2 promoted", "{}", "{1 2}", "{}");
    CHECK(heap.roots[0]->children()[0]->id == 2);
    std::printf("[ok] promotion keeps references to younger objects\n");
}

static void test_write_barrier() {
    std::printf("write barrier:\n");
    Heap heap(1024, 4096);
    make_old_root(heap, 1, 2);
    expect_state(heap, "1 is old", "{}", "{1}", "{}");

    Object* child = heap.allocate(2, 0);
    heap.write(heap.roots[0], 0, child);
    heap.write(heap.roots[0], 1, child);
    expect_state(heap, "write 1 -> 2 twice", "{2}", "{1}", "{1}");
    minor(heap);
    expect_state(heap, "minor GC: 2 lives via 1", "{2}", "{1}", "{1}");
    CHECK(heap.roots[0]->children()[0] != child);
    CHECK(heap.roots[0]->children()[0] == heap.roots[0]->children()[1]);

    heap.write(heap.roots[0], 0, nullptr);
    heap.write(heap.roots[0], 1, nullptr);
    minor(heap);
    expect_state(heap, "references cleared, minor GC", "{}", "{1}", "{}");

    child = heap.allocate(3, 0);
    heap.roots[0]->children()[0] = child;
    heap.minor_gc();
    expect_state(heap, "write 1 -> 3 WITHOUT barrier, minor", "{}", "{1}", "{}");
    CHECK(heap.roots[0]->children()[0] == child);
    std::printf("[ok] barrier keeps object 2; without it object 3 is lost\n");
}

static void test_major() {
    std::printf("major GC:\n");
    Heap heap(1024, 4096);
    make_old_root(heap, 1, 1);
    heap.write(heap.roots[0], 0, heap.allocate(2, 1));
    heap.write(heap.roots[0]->children()[0], 0, heap.roots[0]);
    minor(heap);
    minor(heap);
    expect_state(heap, "old cycle 1 <-> 2", "{}", "{1 2}", "{}");

    Object* young = heap.allocate(3, 1);
    heap.write(young, 0, heap.roots[0]);
    heap.roots = {young};
    major(heap);
    expect_state(heap, "major GC: cycle lives via young 3", "{3}", "{1 2}", "{}");
    CHECK(heap.roots[0] == young);

    heap.roots.clear();
    major(heap);
    expect_state(heap, "3 unrooted, major GC", "{3}", "{1 2}", "{}");
    minor(heap);
    expect_state(heap, "minor GC frees 3", "{}", "{1 2}", "{}");
    major(heap);
    expect_state(heap, "major GC frees promoted cycle", "{}", "{}", "{}");
    CHECK(heap.old_used() == 0);

    make_old_root(heap, 4, 1);
    heap.write(heap.roots[0], 0, heap.allocate(5, 0));
    heap.roots.clear();
    minor(heap);
    expect_state(heap, "dead old 4 -> young 5, minor GC", "{5}", "{4}", "{4}");
    major(heap);
    expect_state(heap, "major GC frees 4", "{5}", "{}", "{}");
    minor(heap);
    expect_state(heap, "minor GC frees 5", "{}", "{}", "{}");
    std::printf("[ok] promoted objects are freed, remembered set is updated\n");
}

static void test_out_of_memory() {
    const std::size_t size = Object::size_for(0);
    Heap heap(4 * size, 8 * size);
    bool thrown = false;
    try {
        for (std::size_t id = 0; id < 100; ++id) heap.roots.push_back(heap.allocate(id, 0));
    } catch (const OutOfMemory& error) {
        std::printf("expected error: %s\n", error.what());
        thrown = true;
    }
    CHECK(thrown);
    CHECK(heap.roots.size() == 12);
    check_invariants(heap);
    CHECK(snapshot(heap).size() == 12);

    heap.roots.resize(1);
    heap.roots.push_back(heap.allocate(100, 0));
    check_invariants(heap);
    CHECK(snapshot(heap).size() == 2);
    std::printf("[ok] full old generation: promotion is deferred, live data is kept\n");
}

static void test_workload() {
    const std::size_t allocations = 100000;
    const std::size_t cache_size = 16;
    Heap heap(4096, 8192);
    heap.roots.assign(cache_size + 2, nullptr);
    Object*& head = heap.roots[cache_size];
    Object*& tail = heap.roots[cache_size + 1];
    head = tail = heap.allocate(0, 1);

    std::size_t list_length = 1;
    for (std::size_t id = 1; id <= allocations; ++id) {
        Object* object = heap.allocate(id, 1);
        if (id % 2000 == 0) {
            heap.write(tail, 0, object);
            tail = object;
            ++list_length;
        } else if (id % 50 == 0) {
            heap.roots[id / 50 % cache_size] = object;
        }
    }
    check_invariants(heap);

    std::size_t expected_id = 0;
    std::size_t visited = 0;
    for (Object* node = head; node != nullptr; node = node->children()[0]) {
        CHECK(node->id == expected_id);
        expected_id += 2000;
        ++visited;
    }
    CHECK(visited == list_length && list_length == 51);

    const Stats automatic = heap.stats();
    CHECK(automatic.minor_collections > 0 && automatic.major_collections > 0);
    CHECK(automatic.promoted > 0 && automatic.old_freed > 0);
    std::printf("workload: %zu allocations, nursery 4096 bytes, old generation 8192 bytes\n"
                "  minor GC: %zu, major GC: %zu\n"
                "  copied: %zu, promoted: %zu, freed from old: %zu\n",
                allocations, automatic.minor_collections, automatic.major_collections,
                automatic.copied, automatic.promoted, automatic.old_freed);

    heap.roots.clear();
    minor(heap);
    minor(heap);
    major(heap);
    CHECK(heap.young_objects().empty() && heap.old_objects().empty());
    std::printf("[ok] long-lived list is intact, everything is freed at the end\n");
}

static void test_random_operations(unsigned promotion_age) {
    std::mt19937 random(5 + promotion_age);
    Heap heap(1024, 2048, promotion_age);
    heap.roots.assign(6, nullptr);
    Graph model;
    std::vector<long> model_roots(6, -1);

    auto expected = [&] {
        Graph graph;
        std::vector<long> pending(model_roots);
        while (!pending.empty()) {
            const long id = pending.back();
            pending.pop_back();
            if (id < 0 || graph.count(id) == 1) continue;
            graph[id] = model.at(id);
            pending.insert(pending.end(), graph[id].begin(), graph[id].end());
        }
        return graph;
    };
    auto pick = [&] {
        Object* object = heap.roots[random() % heap.roots.size()];
        for (unsigned steps = random() % 5; object != nullptr && steps > 0; --steps) {
            if (object->child_count == 0) break;
            Object* child = object->children()[random() % object->child_count];
            if (child == nullptr) break;
            object = child;
        }
        return object;
    };
    auto link = [&](Object* parent, std::size_t index, Object* child) {
        heap.write(parent, index, child);
        model.at(parent->id)[index] = id_of(child);
    };
    auto set_root = [&](std::size_t slot, Object* object) {
        heap.roots[slot] = object;
        model_roots[slot] = id_of(object);
    };

    const std::size_t operations = 20000;
    for (std::size_t id = 0; id < operations; ++id) {
        const unsigned operation = random() % 100;
        const std::size_t slot = random() % heap.roots.size();
        if (operation < 60) {
            try {
                Object* object = heap.allocate(id, random() % 4);
                model[id].assign(object->child_count, -1);
                for (std::size_t i = 0; i < object->child_count; ++i) link(object, i, pick());
                if (random() % 3 == 0) set_root(slot, object);
                Object* parent = pick();
                if (parent != nullptr && parent->child_count > 0 && random() % 3 == 0) {
                    link(parent, random() % parent->child_count, object);
                }
            } catch (const OutOfMemory&) {
                CHECK(snapshot(heap) == expected());
                for (std::size_t i = 0; i < heap.roots.size(); ++i) set_root(i, nullptr);
            }
        } else if (operation < 85) {
            Object* parent = pick();
            if (parent != nullptr && parent->child_count > 0) {
                link(parent, random() % parent->child_count, pick());
            }
        } else if (operation < 95) {
            set_root(slot, nullptr);
        } else if (operation < 98) {
            minor(heap);
        } else {
            major(heap);
            if (heap.young_objects().empty()) {
                CHECK(heap.old_objects().size() == expected().size());
            }
        }
        check_invariants(heap);
        CHECK(snapshot(heap) == expected());
    }

    heap.roots.clear();
    for (int pass = 0; pass < 2; ++pass) {
        for (unsigned i = 0; i < promotion_age; ++i) minor(heap);
        major(heap);
    }
    CHECK(heap.young_objects().empty() && heap.old_objects().empty());
    CHECK(heap.remembered_set().empty() && heap.old_used() == 0);
    std::printf("[ok] %zu random operations match the model, N = %u\n", operations,
                promotion_age);
}

int main() {
    std::printf("=== Stage 3. Generational GC ===\n");
    test_promotion();
    test_write_barrier();
    test_major();
    test_out_of_memory();
    test_workload();
    for (unsigned promotion_age : {1u, 2u, 3u}) test_random_operations(promotion_age);
    std::printf("GENERATIONAL GC: ALL TESTS PASSED\n");
}
