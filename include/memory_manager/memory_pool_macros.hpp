#pragma once

#include "memory_manager/memory_pool.hpp"

#define MEMPOOL_DECLARE(ClassName)                       \
    static void* operator new(std::size_t size);         \
    static void operator delete(void* pointer, std::size_t size); \
private:                                                 \
    static memory_manager::MemoryPool* s_pool_;          \
public:

#define MEMPOOL_IMPLEMENT(ClassName)                     \
    memory_manager::MemoryPool* ClassName::s_pool_ = nullptr; \
                                                         \
    void* ClassName::operator new(const std::size_t size) { \
        if (ClassName::s_pool_ == nullptr) {             \
            ClassName::s_pool_ = new memory_manager::MemoryPool(sizeof(ClassName)); \
        }                                                \
        return ClassName::s_pool_->allocate(size, alignof(ClassName)); \
    }                                                    \
                                                         \
    void ClassName::operator delete(void* const pointer, const std::size_t size) { \
        ClassName::s_pool_->deallocate(pointer, size, alignof(ClassName)); \
    }
