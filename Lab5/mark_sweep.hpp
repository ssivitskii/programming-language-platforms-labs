#ifndef MARK_SWEEP_HPP
#define MARK_SWEEP_HPP

#include <cstddef>
#include <string>
#include <utility>
#include <vector>

namespace mark_sweep {

struct Object {
    std::string name;
    bool marked = false;
    std::vector<Object*> children;
};

inline std::vector<Object*> roots;
inline std::vector<Object*> heap;

inline Object* allocate(std::string name) {
    Object* object = new Object{std::move(name), false, {}};
    heap.push_back(object);
    return object;
}

inline std::size_t mark() {
    std::vector<Object*> worklist;

    auto visit = [&worklist](Object* object) {
        if (object != nullptr && !object->marked) {
            object->marked = true;
            worklist.push_back(object);
        }
    };

    for (Object* root : roots) {
        visit(root);
    }

    std::size_t processed = 0;
    while (!worklist.empty()) {
        Object* object = worklist.back();
        worklist.pop_back();
        ++processed;
        for (Object* child : object->children) {
            visit(child);
        }
    }
    return processed;
}

inline std::size_t sweep() {
    std::vector<Object*> survivors;
    for (Object* object : heap) {
        if (object->marked) {
            object->marked = false;
            survivors.push_back(object);
        } else {
            delete object;
        }
    }
    const std::size_t freed = heap.size() - survivors.size();
    heap = std::move(survivors);
    return freed;
}

inline std::size_t collect() {
    mark();
    return sweep();
}

}

#endif
