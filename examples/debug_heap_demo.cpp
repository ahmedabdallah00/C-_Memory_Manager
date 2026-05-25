#include "memory_manager/debug_heap.hpp"

#include <iostream>
#include <memory_resource>
#include <new>
#include <string>
#include <utility>

struct Enemy {
    int health{};
    std::pmr::string name;

    Enemy(const int hp, std::pmr::string enemy_name)
        : health(hp),
          name(std::move(enemy_name)) {}
};

int main() {
    memory_manager::DebugHeap game_heap{"GameObject"};

    std::cout << "Debug Heap Demo\n";
    std::cout << "===============\n";
    std::cout << "Tracking enabled: "
              << (memory_manager::debug_heap_tracking_enabled() ? "yes (_DEBUG / Debug build)"
                                                                : "no (Release build)")
              << "\n\n";

    const int level_bookmark = memory_manager::get_memory_bookmark();
    std::cout << "Level bookmark: " << level_bookmark << '\n';

    memory_manager::DebugMemoryResource resource{game_heap};

    Enemy* enemy = static_cast<Enemy*>(game_heap.allocate(sizeof(Enemy), alignof(Enemy)));
    new (enemy) Enemy{100, std::pmr::string{"Drone", &resource}};

    std::cout << "Spawned enemy: " << enemy->name << " (HP " << enemy->health << ")\n";
    std::cout << "Live allocations: " << game_heap.stats().live_allocations << '\n';
    std::cout << "Current bytes tracked: " << game_heap.stats().current_bytes << '\n';

    enemy->~Enemy();
    game_heap.deallocate(enemy);

    std::cout << "\nSimulating leak...\n";
    const int leak_start = memory_manager::get_memory_bookmark();
    [[maybe_unused]] void* leaked = game_heap.allocate(128, 16);
    const int leak_end = memory_manager::get_memory_bookmark();

    game_heap.report_leaks(leak_start, leak_end);

    std::cout << "\nMemory layout per allocation:\n";
    std::cout << "  [ AllocHeader 40 B ][ user object ][ guard 4 B ]\n";
    std::cout << "  Signature + alloc# + size + heap + live list links\n";

    return 0;
}
