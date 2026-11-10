#include "allocator.hpp"

#if defined(_MSC_VER)

#include <windows.h>

#include <cassert>
#include <algorithm>

template <typename T>
static T round_up(T numerator, T denominator) {
    return ((numerator % denominator) == 0) ? numerator : (((numerator / denominator) + 1) * denominator);
}

template <typename T>
static T round_up_divide(T numerator, T denominator) {
    return round_up(numerator, denominator) / denominator;
}

static INIT_ONCE system_info_init_once = INIT_ONCE_STATIC_INIT;

static BOOL init_system_info(PINIT_ONCE init_once, PVOID parameter, PVOID *context) {
    std::ignore = init_once;
    std::ignore = context;

    SYSTEM_INFO &system_info = *reinterpret_cast<SYSTEM_INFO *>(parameter);
    GetSystemInfo(&system_info);
    return TRUE;
}

static const SYSTEM_INFO &get_system_info() {
    static SYSTEM_INFO system_info;
    PVOID context;
    BOOL status = InitOnceExecuteOnce(&system_info_init_once, init_system_info, &system_info, &context);
    if (status) {
        return system_info;
    } else {
        throw std::runtime_error("Failed to initialise system info structure"); // Should be impossible.
    }
}

static const SYSTEM_INFO &system_info = get_system_info();

namespace lib {

namespace mem {

Extent::Extent(size_t offset, size_t size) : offset{ offset }, size{ size } {}

size_t Extent::end() const {
    return offset + size;
}

Extent_Map::Extent_Map(lib::vector_view<Extent> extents) : lib::vector_view<Extent>{ extents } {}

Extent_Map::iterator Extent_Map::insert(const Extent &extent) {
    iterator it = coalesce_forward(extent);
    return coalesce_backward(it);
}

Extent_Map::iterator Extent_Map::remove(const Extent &extent) {
    iterator it = upper_bound(extent.offset);
    if (it == end()) {
        throw std::invalid_argument("Extent not found");
    }

    Extent &current_extent = *it; // current_extent.end > extent.offset
    if (current_extent.offset > extent.offset) {
        throw std::invalid_argument("Extent does not cover requested extent's start");
    } else if (current_extent.end() < extent.end()) {
        throw std::invalid_argument("Extent does not cover requested extent's end");
    } else {
        return slice_extent(it, extent);
    }
}

Extent_Map::iterator Extent_Map::lower_bound(size_t offset) {
    return std::ranges::lower_bound(static_cast<base_type &>(*this), offset, {}, &Extent::offset);
}

Extent_Map::iterator Extent_Map::upper_bound(size_t offset) {
    return std::ranges::upper_bound(static_cast<base_type &>(*this), offset, {}, &Extent::end);
}

Extent_Map::iterator Extent_Map::coalesce_forward(const Extent &extent) {
    iterator it = lower_bound(extent.offset);
    if (it != end()) {
        Extent &next_extent = *it;
        if (extent.end() == next_extent.offset) {
            next_extent.size += extent.size;
            next_extent.offset = extent.offset;
            return it;
        }
    }

    return base_type::insert(it, extent);
}

Extent_Map::iterator Extent_Map::coalesce_backward(iterator it) {
    if (it == begin()) {
        return it;
    }

    const Extent &extent = *it;
    iterator previous_it = it - 1;
    Extent &previous_extent = *previous_it;
    if (previous_extent.end() == extent.offset) {
        previous_extent.size += extent.size;
        erase(it);
        return previous_it;
    } else {
        return it;
    }
}

Extent_Map::iterator Extent_Map::insert_non_coalescing(const Extent &extent) {
    return base_type::insert(lower_bound(extent.offset), extent);
}

Extent Extent_Map::remove_extent(size_t size, size_t alignment) {
    for (auto it = begin(); it != end(); ++it) {
        Extent &extent = *it;
        size_t aligned_offset = round_up(extent.offset, alignment);

        if ((aligned_offset - extent.offset) >= extent.size) {
            continue;
        }

        size_t aligned_size = extent.size - (aligned_offset - extent.offset);
        if (aligned_size < size) {
            continue;
        }

        Extent aligned_extent{ aligned_offset, size };
        slice_extent(it, aligned_extent);
        return aligned_extent;
    }

    throw std::runtime_error("Out of extents");
}

Extent_Map::iterator Extent_Map::slice_extent(iterator it, const Extent &requested) {
    Extent &current = *it;
    assert(current.size >= requested.size);
    if (current.offset == requested.offset) {
        if (current.size == requested.size) {
            return erase(it);
        } else {
            current.size -= requested.size;
            current.offset = requested.end();
            return it;
        }
    } else {
        assert(current.offset < requested.offset);
        if (current.end() == requested.end()) {
            current.size = requested.offset - current.offset;
            return it + 1; // TODO: Is this the most correct thing to do here? Since current is split by requested but has no 'after' part, we return the element after?
        } else {
            assert(current.end() >= requested.end());
            Extent new_extent{ requested.end(), current.end() - requested.end() };
            current.size = requested.offset - current.offset;
            return base_type::insert(it + 1, new_extent);
        }
    }
}

Extent Extent_Map::remove(size_t offset) {
    iterator it = lower_bound(offset);
    if (it == end()) {
        throw std::invalid_argument("Extents with offset greater than requested not found");
    }

    Extent extent = *it;
    if (extent.offset != offset) {
        throw std::invalid_argument("Extent with offset not found");
    }

    erase(it);
    return extent;
}

Allocator::Allocator(size_t size) : allocation_size{ round_up(size, static_cast<size_t>(system_info.dwPageSize)) } {
    buffer = VirtualAlloc(NULL, allocation_size, MEM_RESERVE, PAGE_READWRITE);
    if (buffer == NULL) {
        throw std::runtime_error("VirtualAlloc failed");
    }

    initialise_control_structures();
}

Allocator::~Allocator() {
    do_release();
}

void Allocator::do_release() {
    if (VirtualFree(buffer, 0, MEM_RELEASE) == 0) {
        throw std::runtime_error("VirtualFree failed to release");
    }
}

void Allocator::initialise_control_structures() {
    do_commit(0, USER_DATA_PAGE_OFFSET);

    lib::vector_view<Extent> unallocated = get_unallocated_extents();
    unallocated.push_back(Extent{ USER_DATA_PAGE_OFFSET * system_info.dwPageSize, allocation_size - (USER_DATA_PAGE_OFFSET * system_info.dwPageSize) });

    lib::vector_view<Extent> allocated = get_allocated_extents();
    allocated.push_back(Extent{ 0, USER_DATA_PAGE_OFFSET * system_info.dwPageSize });
}

lib::vector_view<Extent> Allocator::get_unallocated_extents() {
    size_t start_offset = system_info.dwPageSize * UNALLOCATED_EXTENTS_PAGE_OFFSET;
    size_t end_offset = system_info.dwPageSize * ALLOCATED_EXTENTS_PAGE_OFFSET;
    return create_view_of_extents(start_offset, end_offset);
}

lib::vector_view<Extent> Allocator::get_allocated_extents() {
    size_t start_offset = system_info.dwPageSize * ALLOCATED_EXTENTS_PAGE_OFFSET;
    size_t end_offset = system_info.dwPageSize * USER_DATA_PAGE_OFFSET;
    return create_view_of_extents(start_offset, end_offset);
}

lib::vector_view<Extent> Allocator::create_view_of_extents(size_t start_offset, size_t end_offset) {
    size_t *size = reinterpret_cast<size_t *>(reinterpret_cast<std::byte *>(buffer) + start_offset);
    Extent *entries = reinterpret_cast<Extent *>(reinterpret_cast<std::byte *>(size) + sizeof(size));
    size_t capacity = (end_offset - (reinterpret_cast<std::byte *>(entries) - reinterpret_cast<std::byte *>(size))) / sizeof(Extent);
    Extent *end_of_storage = entries + capacity;
    return lib::vector_view<Extent>{ size, entries, end_of_storage };
}

[[nodiscard]] void *Allocator::allocate(size_t size, size_t alignment) {
    size_t revised_alignment = (alignment < sizeof(size_t)) ? sizeof(size_t) : alignment;
    size_t revised_size = round_up(size, revised_alignment);

    Extent_Map unallocated{ get_unallocated_extents() };
    Extent_Map allocated{ get_allocated_extents() };
    Extent extent = unallocated.remove_extent(revised_size, revised_alignment);
    allocated.insert_non_coalescing(extent);

    size_t page_offset = extent.offset / system_info.dwPageSize;
    size_t page_count = round_up_divide(extent.size, static_cast<size_t>(system_info.dwPageSize));
    do_commit(page_offset, page_count);

    return reinterpret_cast<std::byte *>(buffer) + extent.offset;
}

void Allocator::free(void *allocation) {
    size_t offset = reinterpret_cast<std::byte *>(allocation) - reinterpret_cast<std::byte *>(buffer);
    Extent_Map allocated{ get_allocated_extents() };
    Extent extent = allocated.remove(offset);
    Extent_Map unallocated{ get_unallocated_extents() };
    unallocated.insert(extent);
}

void Allocator::do_commit(size_t page_offset, size_t page_count) {
    LPVOID block = VirtualAlloc(reinterpret_cast<std::byte *>(buffer) + page_offset * system_info.dwPageSize, system_info.dwPageSize * page_count, MEM_COMMIT, PAGE_READWRITE);
    if (block == NULL) {
        throw std::runtime_error("VirtualAlloc failed to commit");
    }
}

void Allocator::do_decommit(size_t page_offset, size_t page_count) {
    // TODO: Decommit.
    if (VirtualFree(reinterpret_cast<std::byte *>(buffer) + page_offset * system_info.dwPageSize, system_info.dwPageSize * page_count, MEM_DECOMMIT) == 0) {
        throw std::runtime_error("VirtualFree failed to decommit");
    }
}

Memory_Resource::Memory_Resource() : allocator{ 1 << 30 } {}

void *Memory_Resource::do_allocate(size_t size, size_t alignment) {
    return allocator.allocate(size, alignment);
}

void Memory_Resource::do_deallocate(void *buffer, size_t size, size_t alignment) {
    std::ignore = size;
    std::ignore = alignment;
    allocator.free(buffer);
}

bool Memory_Resource::do_is_equal(const std::pmr::memory_resource &other) const noexcept {
    std::ignore = other;
    return false;
}

}

}

#endif