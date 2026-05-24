#include "memory_manager/arena_resource.hpp"

#include <iostream>
#include <memory_resource>
#include <string>
#include <vector>

int main() {
    memory_manager::ArenaResource arena{1024 * 1024};

    std::pmr::vector<std::pmr::string> names{&arena};
    names.emplace_back("WebGPU");
    names.emplace_back("Drones");
    names.emplace_back("AI");

    std::cout << "Stored " << names.size() << " names in the arena\n";
    std::cout << "Used bytes: " << arena.used() << " / " << arena.capacity() << '\n';
    std::cout << "Allocation count: " << arena.stats().allocation_count << '\n';

    arena.reset();
    std::cout << "After reset used bytes: " << arena.used() << '\n';

    return 0;
}
