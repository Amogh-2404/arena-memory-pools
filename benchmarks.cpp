/**
 * Benchmark suite for arena and pool allocators.
 *
 * Requires Google Benchmark library:
 *   https://github.com/google/benchmark
 *
 * Compile:
 *   g++ -std=c++17 -O3 -march=native benchmarks.cpp -lbenchmark -lpthread -o benchmarks
 *
 * Run:
 *   ./benchmarks
 *   ./benchmarks --benchmark_filter=BM_GraphArena
 *   ./benchmarks --benchmark_format=json
 */

#include "arena.hpp"
#include "pool.hpp"
#include <benchmark/benchmark.h>
#include <vector>
#include <memory>

// ============================================================================
// Graph Node Allocation Benchmarks
// ============================================================================

struct Node {
    int value;
    std::vector<Node*> neighbors;

    Node(int v) : value(v) {}
};

/**
 * Baseline: Allocate graph nodes using new/delete.
 */
static void BM_GraphNew(benchmark::State& state) {
    const size_t num_nodes = state.range(0);

    for (auto _ : state) {
        std::vector<Node*> nodes;
        nodes.reserve(num_nodes);

        // Allocate
        for (size_t i = 0; i < num_nodes; i++) {
            nodes.push_back(new Node(static_cast<int>(i)));
        }

        // Cleanup (timed)
        for (auto* node : nodes) {
            delete node;
        }
    }

    state.SetItemsProcessed(state.iterations() * num_nodes);
}

/**
 * Arena: Allocate graph nodes using arena allocator.
 */
static void BM_GraphArena(benchmark::State& state) {
    const size_t num_nodes = state.range(0);
    Arena arena(num_nodes * sizeof(Node) + 1024);

    for (auto _ : state) {
        std::vector<Node*> nodes;
        nodes.reserve(num_nodes);

        // Allocate
        for (size_t i = 0; i < num_nodes; i++) {
            nodes.push_back(arena.allocate<Node>(static_cast<int>(i)));
        }

        arena.reset();
    }

    state.SetItemsProcessed(state.iterations() * num_nodes);
}

BENCHMARK(BM_GraphNew)->Range(1000, 100000);
BENCHMARK(BM_GraphArena)->Range(1000, 100000);

// ============================================================================
// Binary Tree Construction Benchmarks
// ============================================================================

struct TreeNode {
    int value;
    TreeNode* left;
    TreeNode* right;

    TreeNode(int v) : value(v), left(nullptr), right(nullptr) {}
};

/**
 * Build complete binary tree using new/delete.
 */
static TreeNode* build_tree_new(int depth) {
    if (depth == 0) return nullptr;

    TreeNode* root = new TreeNode(depth);
    root->left = build_tree_new(depth - 1);
    root->right = build_tree_new(depth - 1);
    return root;
}

/**
 * Cleanup tree allocated with new.
 */
static void delete_tree(TreeNode* root) {
    if (!root) return;
    delete_tree(root->left);
    delete_tree(root->right);
    delete root;
}

/**
 * Build complete binary tree using arena.
 */
static TreeNode* build_tree_arena(Arena& arena, int depth) {
    if (depth == 0) return nullptr;

    TreeNode* root = arena.allocate<TreeNode>(depth);
    root->left = build_tree_arena(arena, depth - 1);
    root->right = build_tree_arena(arena, depth - 1);
    return root;
}

static void BM_TreeNew(benchmark::State& state) {
    const int depth = state.range(0);

    for (auto _ : state) {
        TreeNode* root = build_tree_new(depth);
        benchmark::DoNotOptimize(root);
        delete_tree(root);
    }
}

static void BM_TreeArena(benchmark::State& state) {
    const int depth = state.range(0);
    // Complete binary tree: 2^(depth+1) - 1 nodes
    size_t num_nodes = (1 << (depth + 1)) - 1;
    Arena arena(num_nodes * sizeof(TreeNode) + 1024);

    for (auto _ : state) {
        TreeNode* root = build_tree_arena(arena, depth);
        benchmark::DoNotOptimize(root);
        arena.reset();
    }
}

BENCHMARK(BM_TreeNew)->DenseRange(10, 18);
BENCHMARK(BM_TreeArena)->DenseRange(10, 18);

// ============================================================================
// Mixed Lifetime Pattern Benchmarks (Pool vs malloc)
// ============================================================================

struct Object {
    int id;
    double data[8];  // 64 bytes total

    Object(int i = 0) : id(i) {
        for (int j = 0; j < 8; j++) {
            data[j] = static_cast<double>(i + j);
        }
    }
};

/**
 * Mixed lifetime pattern: allocate, randomly deallocate 50%, allocate more.
 */
static void BM_MixedLifetimeMalloc(benchmark::State& state) {
    const size_t initial_count = 10000;
    const size_t additional_count = 5000;

    for (auto _ : state) {
        std::vector<Object*> objects;

        // Initial allocation
        for (size_t i = 0; i < initial_count; i++) {
            objects.push_back(new Object(static_cast<int>(i)));
        }

        // Random deallocation (50%)
        for (size_t i = 0; i < initial_count; i += 2) {
            delete objects[i];
            objects[i] = nullptr;
        }

        // Allocate more
        for (size_t i = 0; i < additional_count; i++) {
            objects.push_back(new Object(static_cast<int>(i + initial_count)));
        }

        // Cleanup
        for (auto* obj : objects) {
            if (obj) delete obj;
        }
    }
}

static void BM_MixedLifetimePool(benchmark::State& state) {
    const size_t initial_count = 10000;
    const size_t additional_count = 5000;
    Pool<Object> pool(initial_count + additional_count);

    for (auto _ : state) {
        std::vector<Object*> objects;

        // Initial allocation
        for (size_t i = 0; i < initial_count; i++) {
            objects.push_back(pool.allocate(static_cast<int>(i)));
        }

        // Random deallocation (50%) - objects return to pool
        for (size_t i = 0; i < initial_count; i += 2) {
            pool.deallocate(objects[i]);
            objects[i] = nullptr;
        }

        // Allocate more (reuses freed slots)
        for (size_t i = 0; i < additional_count; i++) {
            objects.push_back(pool.allocate(static_cast<int>(i + initial_count)));
        }

        // Cleanup
        for (auto* obj : objects) {
            if (obj) pool.deallocate(obj);
        }
    }
}

BENCHMARK(BM_MixedLifetimeMalloc);
BENCHMARK(BM_MixedLifetimePool);

// ============================================================================
// Memory-Intensive Allocation (Particle System)
// ============================================================================

struct Particle {
    float x, y, z;
    float vx, vy, vz;
    float lifetime;
    uint32_t color;
};

static void BM_ParticleSystemNew(benchmark::State& state) {
    const size_t num_particles = 50000;

    for (auto _ : state) {
        std::vector<Particle*> particles;
        particles.reserve(num_particles);

        // Spawn particles
        for (size_t i = 0; i < num_particles; i++) {
            particles.push_back(new Particle{
                static_cast<float>(i), 0.0f, 0.0f,
                1.0f, 1.0f, 1.0f,
                1.0f, 0xFFFFFFFF
            });
        }

        // Update (simple simulation)
        for (auto* p : particles) {
            p->x += p->vx;
            p->y += p->vy;
            p->z += p->vz;
            p->lifetime -= 0.016f;
        }

        // Cleanup
        for (auto* p : particles) {
            delete p;
        }
    }
}

static void BM_ParticleSystemArena(benchmark::State& state) {
    const size_t num_particles = 50000;
    Arena arena(num_particles * sizeof(Particle) + 1024);

    for (auto _ : state) {
        std::vector<Particle*> particles;
        particles.reserve(num_particles);

        // Spawn particles
        for (size_t i = 0; i < num_particles; i++) {
            particles.push_back(arena.allocate<Particle>(
                static_cast<float>(i), 0.0f, 0.0f,
                1.0f, 1.0f, 1.0f,
                1.0f, 0xFFFFFFFF
            ));
        }

        // Update
        for (auto* p : particles) {
            p->x += p->vx;
            p->y += p->vy;
            p->z += p->vz;
            p->lifetime -= 0.016f;
        }

        arena.reset();
    }
}

BENCHMARK(BM_ParticleSystemNew);
BENCHMARK(BM_ParticleSystemArena);

// ============================================================================
// Main
// ============================================================================

BENCHMARK_MAIN();
