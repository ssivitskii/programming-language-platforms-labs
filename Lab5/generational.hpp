#ifndef GENERATIONAL_HPP
#define GENERATIONAL_HPP

#include <algorithm>
#include <cstddef>
#include <cstring>
#include <memory>
#include <new>
#include <stdexcept>
#include <utility>
#include <vector>

namespace generational {

struct OutOfMemory : std::runtime_error {
    using std::runtime_error::runtime_error;
};

struct Object {
    Object* forwarding;
    std::size_t id;
    std::size_t child_count;
    unsigned age;
    bool old;
    bool marked;
    bool remembered;

    Object** children() { return reinterpret_cast<Object**>(this + 1); }
    std::size_t size() const { return size_for(child_count); }
    static std::size_t size_for(std::size_t child_count) {
        return sizeof(Object) + child_count * sizeof(Object*);
    }
};

struct Stats {
    std::size_t minor_collections = 0;
    std::size_t major_collections = 0;
    std::size_t copied = 0;
    std::size_t promoted = 0;
    std::size_t old_freed = 0;
};

class Heap {
public:
    std::vector<Object*> roots;

    Heap(std::size_t nursery_capacity, std::size_t old_capacity, unsigned promotion_age = 2)
        : nursery_capacity_(nursery_capacity),
          old_capacity_(old_capacity),
          promotion_age_(promotion_age),
          from_space_(new std::byte[nursery_capacity]),
          to_space_(new std::byte[nursery_capacity]),
          free_(from_space_.get()) {}

    Heap(const Heap&) = delete;
    Heap& operator=(const Heap&) = delete;

    ~Heap() {
        for (Object* object : old_) ::operator delete(object);
    }

    Object* allocate(std::size_t id, std::size_t child_count) {
        const std::size_t size = Object::size_for(child_count);
        if (size > nursery_capacity_) {
            throw OutOfMemory("allocation failed: object is larger than nursery");
        }
        for (unsigned i = 0; i <= promotion_age_ && size > nursery_available(); ++i) {
            minor_gc();
        }
        if (size > nursery_available()) {
            throw OutOfMemory("allocation failed: both generations are full of live objects");
        }
        Object* object = new (free_) Object{nullptr, id, child_count, 0, false, false, false};
        for (std::size_t i = 0; i < child_count; ++i) {
            new (object->children() + i) Object*(nullptr);
        }
        free_ += size;
        return object;
    }

    void write(Object* parent, std::size_t index, Object* child) {
        parent->children()[index] = child;
        if (parent->old && is_young(child)) {
            remember(parent);
        }
    }

    void minor_gc() {
        ++stats_.minor_collections;
        std::byte* scan = to_space_.get();
        free_ = to_space_.get();
        promoted_.clear();
        promotion_deferred_ = false;

        for (Object*& root : roots) root = evacuate(root);
        for (Object* object : remembered_) evacuate_children(object);

        std::size_t next_promoted = 0;
        while (scan != free_ || next_promoted != promoted_.size()) {
            if (scan != free_) {
                Object* object = reinterpret_cast<Object*>(scan);
                evacuate_children(object);
                scan += object->size();
            } else {
                evacuate_children(promoted_[next_promoted++]);
            }
        }
        std::swap(from_space_, to_space_);

        for (Object* object : promoted_) remember(object);
        refresh_remembered_set();

        if (promotion_deferred_) major_gc();
    }

    void major_gc() {
        ++stats_.major_collections;
        std::vector<Object*> worklist;
        auto visit = [&worklist](Object* object) {
            if (object != nullptr && object->old && !object->marked) {
                object->marked = true;
                worklist.push_back(object);
            }
        };
        auto visit_children = [&visit](Object* object) {
            for (std::size_t i = 0; i < object->child_count; ++i) {
                visit(object->children()[i]);
            }
        };

        for (Object* root : roots) visit(root);
        for (Object* object : young_objects()) visit_children(object);
        while (!worklist.empty()) {
            Object* object = worklist.back();
            worklist.pop_back();
            visit_children(object);
        }

        for (Object* object : remembered_) object->remembered = object->marked;
        refresh_remembered_set();

        std::vector<Object*> survivors;
        for (Object* object : old_) {
            if (object->marked) {
                object->marked = false;
                survivors.push_back(object);
            } else {
                old_used_ -= object->size();
                ++stats_.old_freed;
                ::operator delete(object);
            }
        }
        old_ = std::move(survivors);
    }

    static bool is_young(const Object* object) { return object != nullptr && !object->old; }

    static bool has_young_child(Object* object) {
        return std::any_of(object->children(), object->children() + object->child_count,
                           is_young);
    }

    std::vector<Object*> young_objects() const {
        std::vector<Object*> result;
        for (std::byte* p = from_space_.get(); p != free_;) {
            result.push_back(reinterpret_cast<Object*>(p));
            p += result.back()->size();
        }
        return result;
    }

    const std::vector<Object*>& old_objects() const { return old_; }
    const std::vector<Object*>& remembered_set() const { return remembered_; }
    const Stats& stats() const { return stats_; }
    std::size_t old_used() const { return old_used_; }
    std::size_t nursery_available() const {
        return nursery_capacity_ - (free_ - from_space_.get());
    }

private:
    Object* evacuate(Object* object) {
        if (!is_young(object)) return object;
        if (object->forwarding != nullptr) return object->forwarding;

        const std::size_t size = object->size();
        bool promote = object->age + 1 >= promotion_age_;
        if (promote && size > old_capacity_ - old_used_) {
            promote = false;
            promotion_deferred_ = true;
        }

        std::byte* memory = promote ? static_cast<std::byte*>(::operator new(size)) : free_;
        std::memcpy(memory, object, size);
        Object* moved = reinterpret_cast<Object*>(memory);
        ++moved->age;
        if (promote) {
            moved->old = true;
            old_used_ += size;
            old_.push_back(moved);
            promoted_.push_back(moved);
            ++stats_.promoted;
        } else {
            free_ += size;
            ++stats_.copied;
        }
        object->forwarding = moved;
        return moved;
    }

    void evacuate_children(Object* object) {
        for (std::size_t i = 0; i < object->child_count; ++i) {
            object->children()[i] = evacuate(object->children()[i]);
        }
    }

    void remember(Object* object) {
        if (!object->remembered) {
            object->remembered = true;
            remembered_.push_back(object);
        }
    }

    void refresh_remembered_set() {
        auto stale = [](Object* object) {
            object->remembered = object->remembered && has_young_child(object);
            return !object->remembered;
        };
        remembered_.erase(std::remove_if(remembered_.begin(), remembered_.end(), stale),
                          remembered_.end());
    }

    std::size_t nursery_capacity_;
    std::size_t old_capacity_;
    unsigned promotion_age_;

    std::unique_ptr<std::byte[]> from_space_;
    std::unique_ptr<std::byte[]> to_space_;
    std::byte* free_;

    std::vector<Object*> old_;
    std::size_t old_used_ = 0;
    std::vector<Object*> remembered_;

    std::vector<Object*> promoted_;
    bool promotion_deferred_ = false;
    Stats stats_;
};

}

#endif
