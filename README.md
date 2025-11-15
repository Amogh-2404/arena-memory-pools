# Code Examples: Arena and Memory Pool Allocators

This directory contains production-ready implementations and benchmarks for arena and pool allocators discussed in the article.

## Contents

- **`arena.hpp`**: Production-quality arena allocator with block chaining, alignment, RAII
- **`pool.hpp`**: Production-quality fixed-size pool allocator
- **`benchmarks.cpp`**: Google Benchmark suite comparing allocators
- **`examples.cpp`**: Usage examples demonstrating integration with STL

## Requirements

### Compiler
- C++17 or later
- GCC 9+, Clang 10+, or MSVC 2019+

### Dependencies
- [Google Benchmark](https://github.com/google/benchmark) (for benchmarks only)

## Building

### Install Google Benchmark (Ubuntu/Debian)

```bash
sudo apt-get install libbenchmark-dev
```

### Install Google Benchmark (macOS with Homebrew)

```bash
brew install google-benchmark
```

### Install Google Benchmark (from source)

```bash
git clone https://github.com/google/benchmark.git
cd benchmark
cmake -E make_directory "build"
cmake -E chdir "build" cmake -DBENCHMARK_DOWNLOAD_DEPENDENCIES=on -DCMAKE_BUILD_TYPE=Release ../
cmake --build "build" --config Release
sudo cmake --build "build" --config Release --target install
```

### Compile Benchmarks

```bash
# With Google Benchmark installed system-wide
g++ -std=c++17 -O3 -march=native benchmarks.cpp -lbenchmark -lpthread -o benchmarks

# Or with Clang
clang++ -std=c++17 -O3 -march=native benchmarks.cpp -lbenchmark -lpthread -o benchmarks
```

### Compile Examples

```bash
g++ -std=c++17 -O3 examples.cpp -o examples
```

## Running

### Benchmarks

```bash
./benchmarks

# Run specific benchmarks
./benchmarks --benchmark_filter=BM_GraphArena

# Output in JSON format
./benchmarks --benchmark_format=json > results.json

# Control iterations
./benchmarks --benchmark_min_time=5.0
```

### Examples

```bash
./examples
```

## Profiling

### Cache Analysis with Valgrind

```bash
# Compile without optimization for better callgraph
g++ -std=c++17 -g benchmarks.cpp -lbenchmark -lpthread -o benchmarks_debug

# Run cachegrind
valgrind --tool=cachegrind ./benchmarks_debug --benchmark_filter=BM_GraphNew/100000

# View results
cg_annotate cachegrind.out.<pid>
```

### Performance Analysis with perf (Linux)

```bash
# Cache misses
perf stat -e cache-misses,cache-references,L1-dcache-load-misses,LLC-load-misses \
    ./benchmarks --benchmark_filter=BM_GraphArena/100000

# Record and analyze
perf record -g ./benchmarks --benchmark_filter=BM_GraphNew/100000
perf report
```

### Memory Leaks with Valgrind

```bash
valgrind --tool=memcheck --leak-check=full ./examples
```

## Expected Benchmark Results

On a typical modern CPU (e.g., AMD Ryzen 5950X, Intel Core i9), you should see:

- **Graph allocation (100,000 nodes)**: 50-100x speedup (malloc: ~2-3ms, arena: ~30-50μs)
- **Tree construction (1M nodes)**: 60-90x speedup
- **Mixed lifetime pattern**: 30-50x speedup

Results vary based on:
- CPU architecture (cache sizes, memory bandwidth)
- System allocator (glibc malloc, jemalloc, tcmalloc)
- System load and thermal throttling

## File Descriptions

### arena.hpp

Production arena allocator with:
- Proper alignment handling (arbitrary alignment requirements)
- Block chaining for growth (when arena exhausted)
- Diagnostic functions (bytes_allocated, bytes_reserved, num_blocks)
- RAII reset mechanism (Arena::Mark for scoped reset)
- Type-safe allocation templates

**Usage**:
```cpp
#include "arena.hpp"

Arena arena(1024 * 1024);  // 1MB
int* num = arena.allocate<int>(42);
Node* node = arena.allocate<Node>(args...);

// RAII scoped reset
{
    Arena::Mark mark(arena);
    // temporary allocations
} // automatic reset
```

### pool.hpp

Production fixed-size pool allocator with:
- Type safety (templated on object type)
- Free-list management with O(1) allocate/deallocate
- Diagnostic capabilities (allocated, available, is_full)
- Bounds checking in deallocate
- Constructor forwarding

**Usage**:
```cpp
#include "pool.hpp"

Pool<Enemy> enemy_pool(1000);
Enemy* e = enemy_pool.allocate(x, y, health);
// ... use enemy
enemy_pool.deallocate(e);  // return to pool
```

### benchmarks.cpp

Google Benchmark suite including:
- **Graph node allocation**: Compare malloc vs arena (varying node counts)
- **Binary tree construction**: Compare malloc vs arena
- **Mixed lifetime pattern**: Compare malloc vs pool
- **STL integration**: pmr::vector with arena vs standard allocator

Each benchmark runs 1000+ iterations with statistical analysis.

### examples.cpp

Practical usage examples:
- Basic arena allocation
- Pool allocator with game entities
- STL integration (pmr::vector, pmr::map with custom allocator)
- Per-frame arena pattern (game engine style)
- RAII reset mechanisms

## Customization

### Tuning Arena Size

```cpp
// Small arena for short-lived allocations
Arena small_arena(64 * 1024);  // 64KB

// Large arena for bulk allocations
Arena large_arena(100 * 1024 * 1024);  // 100MB
```

### Tuning Pool Capacity

```cpp
// Size pool based on expected maximum objects
Pool<Projectile> projectile_pool(5000);  // Max 5000 projectiles
Pool<Particle> particle_pool(50000);     // Max 50k particles
```

## Common Issues

### Benchmark: "library not found -lbenchmark"

Solution: Install Google Benchmark or specify library path:
```bash
g++ benchmarks.cpp -L/path/to/benchmark/lib -lbenchmark -lpthread
```

### Runtime: "bad_alloc" exception

Solution: Arena exhausted. Increase arena size or use block chaining arena (default in arena.hpp).

### Valgrind: "still reachable" memory

Expected: Arena holds memory until destruction. Not a leak if arena is properly scoped.

## Integration into Your Project

### Header-Only Usage

Both `arena.hpp` and `pool.hpp` are header-only. Simply:

```cpp
#include "path/to/arena.hpp"
#include "path/to/pool.hpp"
```

### CMake Integration

```cmake
# CMakeLists.txt
add_executable(my_app main.cpp)
target_include_directories(my_app PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/path/to/headers)
target_compile_features(my_app PRIVATE cxx_std_17)
```

### Makefile Integration

```makefile
CXX = g++
CXXFLAGS = -std=c++17 -O3 -march=native -I./path/to/headers

my_app: main.o
	$(CXX) $(CXXFLAGS) -o $@ $^
```

## Performance Tips

1. **Profile first**: Use perf or Valgrind to confirm allocation is a bottleneck
2. **Size arenas appropriately**: Oversizing wastes memory, undersizing causes chaining
3. **Use RAII resets**: Arena::Mark ensures cleanup even on exceptions
4. **Consider thread-local arenas**: For multithreaded code, avoid lock contention
5. **Benchmark with realistic data**: Benchmark patterns should match your workload

## References

See the main article and LEARNING_RESOURCES.md for detailed explanations, theory, and further reading.

## License

Code provided as-is for educational purposes. Use freely in your projects with attribution.

---

*These implementations are production-quality but should be tested thoroughly in your specific environment before deployment.*
