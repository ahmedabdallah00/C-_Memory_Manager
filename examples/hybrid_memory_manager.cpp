#include "memory_manager/hybrid_arena.hpp"
#include "memory_manager/memory_pool.hpp"
#include "memory_manager/memory_pool_macros.hpp"

#include <cstdint>
#include <iostream>
#include <memory_resource>
#include <string>

namespace {

struct alignas(64) SimdPacket {
    float values[16]{};
};

struct Behavior {
    virtual ~Behavior() = default;
    [[nodiscard]] virtual int tick() const = 0;
    [[nodiscard]] virtual Behavior* clone(memory_manager::HybridArena& arena) const = 0;
};

struct DroneBehavior final : Behavior {
    explicit DroneBehavior(const int power) : power_(power) {}

    [[nodiscard]] int tick() const override {
        return power_;
    }

    [[nodiscard]] Behavior* clone(memory_manager::HybridArena& arena) const override {
        return arena.create<DroneBehavior>(*this);
    }

    int power_{};
};

class Bullet {
public:
    MEMPOOL_DECLARE(Bullet)

    explicit Bullet(const float speed) : speed_(speed) {}

    [[nodiscard]] float speed() const noexcept {
        return speed_;
    }

private:
    float speed_{};
};

} // namespace

MEMPOOL_IMPLEMENT(Bullet)

int main() {
    std::cout << "Hybrid Memory Manager Console Demo\n";
    std::cout << "===================================\n\n";

    memory_manager::HybridArena frame_arena{64 * 1024};
    memory_manager::MemoryPool bullet_pool{sizeof(Bullet)};

    std::cout << "[Arena] frame scratch for temporary PMR containers\n";
    std::pmr::vector<int> path_nodes{&frame_arena};
    for (int i = 0; i < 128; ++i) {
        path_nodes.push_back(i);
    }

    SimdPacket* packet = frame_arena.create<SimdPacket>();
    std::cout << "  SIMD packet allocated at aligned address: "
              << static_cast<void*>(packet) << '\n';

    Behavior* behavior = frame_arena.create<DroneBehavior>(42);
    Behavior* clone = behavior->clone(frame_arena);
    std::cout << "  Polymorphic clone tick values: " << behavior->tick() << ", " << clone->tick() << '\n';

    std::cout << "\n[Pool] long-lived fixed-size bullets\n";
    Bullet* first = new Bullet{120.0F};
    Bullet* second = new Bullet{240.0F};
    std::cout << "  Bullet speeds: " << first->speed() << ", " << second->speed() << '\n';
    std::cout << "  Pool slice size: " << bullet_pool.slice_size()
              << " bytes (object size " << bullet_pool.object_size() << ")\n";
    std::cout << "  Internal waste per slice: " << bullet_pool.internal_waste_per_slice() << " bytes\n";

    delete first;
    delete second;
    std::cout << "  Live pool objects after delete: " << bullet_pool.live_count() << '\n';

    frame_arena.destroy(clone);
    frame_arena.destroy(behavior);
    frame_arena.destroy(packet);
    frame_arena.reset();

    std::cout << "\n[Virtual Memory]\n";
    std::cout << "  Arena used bytes after reset: " << frame_arena.used() << '\n';
    std::cout << "  Arena committed bytes: " << frame_arena.committed() << '\n';
    std::cout << "  Arena reserved bytes: " << frame_arena.capacity() << '\n';

    std::cout << "\nAll subsystems exercised successfully.\n";
    return 0;
}
