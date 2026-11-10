#pragma once

#include "vector_view.hpp"

#include <memory_resource>

namespace lib {

namespace mem {

struct Extent {
    size_t offset;
    size_t size;
    Extent(size_t offset, size_t size);
    size_t end() const;
};

struct Extent_Map : private lib::vector_view<Extent> {
    Extent_Map(lib::vector_view<Extent> extents);
    iterator insert(const Extent &extent);
    iterator remove(const Extent &extent);
    iterator insert_non_coalescing(const Extent &extent);
    Extent remove_extent(size_t size, size_t alignment);
    Extent remove(size_t offset);
private:
    using base_type = lib::vector_view<Extent>;
    iterator lower_bound(size_t offset);
    iterator upper_bound(size_t offset);
    iterator coalesce_forward(const Extent &extent);
    iterator coalesce_backward(iterator it);
    iterator slice_extent(iterator it, const Extent &requested);
};

struct Allocator {
    Allocator(size_t size);
    ~Allocator();
    [[nodiscard]] void *allocate(size_t size, size_t alignment = sizeof(size_t));
    void free(void *allocation);
private:
    size_t allocation_size;
    static constexpr size_t UNALLOCATED_EXTENTS_PAGE_OFFSET = 0;
    static constexpr size_t ALLOCATED_EXTENTS_PAGE_OFFSET = 1;
    static constexpr size_t USER_DATA_PAGE_OFFSET = 2;
    void *buffer;
    void initialise_control_structures();
    lib::vector_view<Extent> get_allocated_extents();
    lib::vector_view<Extent> get_unallocated_extents();
    lib::vector_view<Extent> create_view_of_extents(size_t start_offset, size_t end_offset);
    void do_commit(size_t page_offset, size_t page_count);
    void do_decommit(size_t page_offset, size_t page_count);
    void do_release();
};

struct Memory_Resource : std::pmr::memory_resource {
    Memory_Resource();
    void *do_allocate(size_t size, size_t alignment);
    void do_deallocate(void *buffer, size_t size, size_t alignment = 0);
    bool do_is_equal(const std::pmr::memory_resource &other) const noexcept;
private:
    Allocator allocator;
};

}

using allocator = mem::Allocator;
using memory_resource = mem::Memory_Resource;

}