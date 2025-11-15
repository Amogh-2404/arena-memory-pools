/**
 * Usage examples for arena and pool allocators.
 *
 * Compile:
 *   g++ -std=c++17 -O2 examples.cpp -o examples
 *
 * Run:
 *   ./examples
 */

#include "arena.hpp"
#include "pool.hpp"
#include <iostream>
#include <vector>
#include <memory_resource>
#include <chrono>

// ============================================================================
// Example 1: Basic Arena Usage
// ============================================================================

void example_basic_arena() {
    std::cout << "=== Example 1: Basic Arena Usage ===\n";

    Arena arena(1024 * 1024);  // 1MB arena

    // Allocate primitive types
    int* num = arena.allocate<int>(42);
    std::cout << "Allocated int: " << *num << "\n";

    // Allocate custom types
    struct Point {
        float x, y, z;
        Point(float x_, float y_, float z_) : x(x_), y(y_), z(z_) {}
    };

    Point* p1 = arena.allocate<Point>(1.0f, 2.0f, 3.0f);
    std::cout << "Allocated Point: (" << p1->x << ", " << p1->y << ", " << p1->z << ")\n";

    // Allocate array
    float* array = arena.allocate_array<float>(100);
    array[50] = 3.14f;
    std::cout << "Allocated array[50]: " << array[50] << "\n";

    // Diagnostic information
    std::cout << "Bytes allocated: " << arena.bytes_allocated() << "\n";
    std::cout << "Bytes reserved: " << arena.bytes_reserved() << "\n";
    std::cout << "Utilization: " << (arena.utilization() * 100) << "%\n";
    std::cout << "Num blocks: " << arena.num_blocks() << "\n";

    arena.reset();
    std::cout << "After reset - Bytes allocated: " << arena.bytes_allocated() << "\n\n";
}

// ============================================================================
// Example 2: RAII Arena Reset
// ============================================================================

void example_arena_raii() {
    std::cout << "=== Example 2: RAII Arena Reset ===\n";

    Arena arena(1024);

    int* persistent = arena.allocate<int>(100);
    std::cout << "Allocated persistent int: " << *persistent << "\n";
    std::cout << "Bytes allocated: " << arena.bytes_allocated() << "\n";

    {
        Arena::Mark mark(arena);  // Save state

        // Temporary allocations
        int* temp1 = arena.allocate<int>(200);
        int* temp2 = arena.allocate<int>(300);
        std::cout << "Temporary allocations: " << *temp1 << ", " << *temp2 << "\n";
        std::cout << "Bytes allocated (with temps): " << arena.bytes_allocated() << "\n";

        // Automatic reset when mark destroyed
    }

    std::cout << "After RAII reset - Bytes allocated: " << arena.bytes_allocated() << "\n";
    std::cout << "Persistent value still valid: " << *persistent << "\n\n";
}

// ============================================================================
// Example 3: Basic Pool Usage
// ============================================================================

void example_basic_pool() {
    std::cout << "=== Example 3: Basic Pool Usage ===\n";

    struct Enemy {
        float x, y;
        int health;

        Enemy(float x_, float y_, int h = 100)
            : x(x_), y(y_), health(h) {
            std::cout << "  Enemy(" << x << ", " << y << ", " << health << ") constructed\n";
        }

        ~Enemy() {
            std::cout << "  Enemy(" << x << ", " << y << ") destroyed\n";
        }
    };

    Pool<Enemy> enemy_pool(10);

    // Allocate enemies
    Enemy* e1 = enemy_pool.allocate(100.0f, 200.0f);
    Enemy* e2 = enemy_pool.allocate(150.0f, 250.0f, 80);

    std::cout << "Pool status: " << enemy_pool.allocated() << " allocated, "
              << enemy_pool.available() << " available\n";

    // Deallocate e1 - returns to pool
    enemy_pool.deallocate(e1);

    std::cout << "After deallocating e1: " << enemy_pool.allocated() << " allocated, "
              << enemy_pool.available() << " available\n";

    // Allocate e3 - reuses e1's slot
    Enemy* e3 = enemy_pool.allocate(300.0f, 400.0f, 120);

    // Cleanup
    enemy_pool.deallocate(e2);
    enemy_pool.deallocate(e3);

    std::cout << "Pool empty: " << (enemy_pool.is_empty() ? "yes" : "no") << "\n\n";
}

// ============================================================================
// Example 4: Game Engine Per-Frame Arena
// ============================================================================

void example_per_frame_arena() {
    std::cout << "=== Example 4: Per-Frame Arena Pattern ===\n";

    struct DrawCall {
        int mesh_id;
        float transform[16];

        DrawCall(int id) : mesh_id(id) {
            for (int i = 0; i < 16; i++) {
                transform[i] = static_cast<float>(i);
            }
        }
    };

    Arena frame_arena(64 * 1024);  // 64KB per frame

    // Simulate 3 frames
    for (int frame = 0; frame < 3; frame++) {
        std::cout << "Frame " << frame << ":\n";

        // Allocate frame data
        std::vector<DrawCall*> draw_calls;
        for (int i = 0; i < 100; i++) {
            draw_calls.push_back(frame_arena.allocate<DrawCall>(i));
        }

        std::cout << "  Generated " << draw_calls.size() << " draw calls\n";
        std::cout << "  Frame memory: " << frame_arena.bytes_allocated() << " bytes\n";

        // Process frame...
        // Render...

        // End of frame: reset arena
        frame_arena.reset();
        std::cout << "  Frame complete, arena reset\n";
    }

    std::cout << "\n";
}

// ============================================================================
// Example 5: STL Integration with pmr
// ============================================================================

void example_pmr_integration() {
    std::cout << "=== Example 5: C++17 pmr Integration ===\n";

    // Using std::pmr::monotonic_buffer_resource (standard library arena)
    char buffer[4096];
    std::pmr::monotonic_buffer_resource arena(buffer, sizeof(buffer));

    // STL containers using custom allocator
    std::pmr::vector<int> vec(&arena);
    for (int i = 0; i < 100; i++) {
        vec.push_back(i);
    }

    std::pmr::string str(&arena);
    str = "Allocated in arena!";

    std::cout << "Vector size: " << vec.size() << "\n";
    std::cout << "String: " << str << "\n";
    std::cout << "Total memory from stack buffer: " << sizeof(buffer) << " bytes\n\n";
}

// ============================================================================
// Example 6: Performance Comparison
// ============================================================================

void example_performance_comparison() {
    std::cout << "=== Example 6: Performance Comparison ===\n";

    const size_t num_objects = 100000;

    struct Node {
        int value;
        std::vector<Node*> neighbors;
        Node(int v) : value(v) {}
    };

    // Measure malloc/new
    auto start = std::chrono::high_resolution_clock::now();
    {
        std::vector<Node*> nodes;
        for (size_t i = 0; i < num_objects; i++) {
            nodes.push_back(new Node(static_cast<int>(i)));
        }
        for (auto* n : nodes) {
            delete n;
        }
    }
    auto end = std::chrono::high_resolution_clock::now();
    auto malloc_time = std::chrono::duration_cast<std::chrono::microseconds>(end - start).count();

    // Measure arena
    start = std::chrono::high_resolution_clock::now();
    {
        Arena arena(num_objects * sizeof(Node) + 1024);
        std::vector<Node*> nodes;
        for (size_t i = 0; i < num_objects; i++) {
            nodes.push_back(arena.allocate<Node>(static_cast<int>(i)));
        }
        arena.reset();
    }
    end = std::chrono::high_resolution_clock::now();
    auto arena_time = std::chrono::duration_cast<std::chrono::microseconds>(end - start).count();

    std::cout << "Allocating " << num_objects << " objects:\n";
    std::cout << "  malloc/new: " << malloc_time << " μs\n";
    std::cout << "  Arena:      " << arena_time << " μs\n";
    std::cout << "  Speedup:    " << (static_cast<double>(malloc_time) / arena_time) << "x\n\n";
}

// ============================================================================
// Main
// ============================================================================

int main() {
    std::cout << "Arena and Pool Allocator Examples\n";
    std::cout << "==================================\n\n";

    example_basic_arena();
    example_arena_raii();
    example_basic_pool();
    example_per_frame_arena();
    example_pmr_integration();
    example_performance_comparison();

    std::cout << "All examples completed successfully!\n";

    return 0;
}
