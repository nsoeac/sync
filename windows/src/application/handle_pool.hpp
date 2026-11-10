#pragma once

#include <common/allocator/allocator.hpp>

struct Handle {
    Handle(size_t index) : index{ index } {}
private:
    size_t index;
};

struct Pool {
    Pool() : monotonic_buffer_resource{ &memory_resource, 1 << 20 }, handles{ &memory_resource } {}

    template <typename T, typename... Ts>
    Handle construct(Ts &&...args) {
        size_t index = handles.size();

        T *location = reinterpret_cast<T *>(monotonic_buffer_resource.allocate(sizeof(T)));
        std::construct_at(location, std::forward<Ts>(args)...);

        handles.push_back(location);
        return Handle{ index };
    }

    template <typename T>
    const T *get(const Handle &handle) const {
        if (handle.index >= handles.size()) {
            throw std::runtime_error("Invalid handle index");
        }

        return static_cast<T *>(handles[handle.index]);
    }

    template <typename T>
    T *get(const Handle &handle) {
        return const_cast<T *>(std::as_const(*this).get(handle));
    }

    void reset() {
        monotonic_buffer_resource.release();
        handles.clear();
    }
private:
    lib::memory_resource memory_resource;
    std::pmr::monotonic_buffer_resource monotonic_buffer_resource;
    std::pmr::vector<void *> handles;
};