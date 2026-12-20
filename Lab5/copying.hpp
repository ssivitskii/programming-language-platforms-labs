#ifndef COPYING_HPP
#define COPYING_HPP

#include <cstddef>
#include <cstring>
#include <memory>
#include <new>
#include <stdexcept>
#include <utility>
#include <vector>

namespace copying {

struct OutOfMemory : std::runtime_error {
    using std::runtime_error::runtime_error;
};

struct Object {
    Object* forwarding;
    std::size_t id;
    std::size_t child_count;

    Object** children() { return reinterpret_cast<Object**>(this + 1); }
    std::size_t size() const { return size_for(child_count); }
    static std::size_t size_for(std::size_t child_count) {
        return sizeof(Object) + child_count * sizeof(Object*);
    }
};

class Heap {
public:
    std::vector<Object*> roots;

    std::size_t to_space_capacity;

    explicit Heap(std::size_t capacity)
        : to_space_capacity(capacity),
          capacity_(capacity),
          from_space_(new std::byte[capacity]),
          to_space_(new std::byte[capacity]),
          free_(from_space_.get()) {}

    Object* allocate(std::size_t id, std::size_t child_count) {
        const std::size_t size = Object::size_for(child_count);
        if (size > available()) {
            collect();
        }
        if (size > available()) {
            throw OutOfMemory("allocation failed: from-space is full of live objects");
        }
        Object* object = new (free_) Object{nullptr, id, child_count};
        for (std::size_t i = 0; i < child_count; ++i) {
            new (object->children() + i) Object*(nullptr);
        }
        free_ += size;
        return object;
    }

    void collect() {
        std::byte* scan = to_space_.get();
        free_ = to_space_.get();

        for (Object*& root : roots) {
            root = copy(root);
        }
        while (scan != free_) {
            Object* object = reinterpret_cast<Object*>(scan);
            for (std::size_t i = 0; i < object->child_count; ++i) {
                object->children()[i] = copy(object->children()[i]);
            }
            scan += object->size();
        }
        std::swap(from_space_, to_space_);
    }

    std::size_t used() const { return free_ - from_space_.get(); }
    std::size_t available() const { return capacity_ - used(); }

    std::vector<Object*> objects() const {
        std::vector<Object*> result;
        for (std::byte* p = from_space_.get(); p != free_;) {
            result.push_back(reinterpret_cast<Object*>(p));
            p += result.back()->size();
        }
        return result;
    }

private:
    Object* copy(Object* object) {
        if (object == nullptr) return nullptr;
        if (object->forwarding != nullptr) return object->forwarding;

        const std::size_t size = object->size();
        const std::size_t copied = free_ - to_space_.get();
        if (size > to_space_capacity - copied) {
            throw OutOfMemory("collection failed: survivors do not fit into to-space");
        }
        Object* moved = reinterpret_cast<Object*>(free_);
        std::memcpy(free_, object, size);
        free_ += size;
        object->forwarding = moved;
        return moved;
    }

    std::size_t capacity_;
    std::unique_ptr<std::byte[]> from_space_;
    std::unique_ptr<std::byte[]> to_space_;
    std::byte* free_;
};

}

#endif
