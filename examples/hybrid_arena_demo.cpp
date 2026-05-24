#include "memory_manager/hybrid_arena.hpp"

#include <iostream>
#include <memory_resource>
#include <string>
#include <utility>
#include <vector>

struct Entity {
    int id{};
    std::pmr::string name;

    Entity(const int entity_id, std::pmr::string entity_name)
        : id(entity_id),
          name(std::move(entity_name)) {}
};

int main() {
    memory_manager::HybridArena arena{memory_manager::HybridArena::default_reserve_size};

    std::pmr::vector<Entity> entities{&arena};
    entities.emplace_back(1, std::pmr::string{"Drone", &arena});
    entities.emplace_back(2, std::pmr::string{"WebGPU Upload Buffer", &arena});

    auto* temporary = arena.create<Entity>(3, std::pmr::string{"AI Scratch Object", &arena});

    std::cout << "Entities: " << entities.size() << '\n';
    std::cout << "Temporary object: " << temporary->name << '\n';
    std::cout << "Used bytes: " << arena.used() << '\n';
    std::cout << "Committed bytes: " << arena.committed() << '\n';
    std::cout << "Reserved bytes: " << arena.capacity() << '\n';

    arena.destroy(temporary);
    arena.reset();

    std::cout << "After reset used bytes: " << arena.used() << '\n';

    return 0;
}
