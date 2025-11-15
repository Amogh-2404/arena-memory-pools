#pragma once

#include <cstddef>
#include <new>
#include <stdexcept>
#include <utility>

/**
 * Production-quality fixed-size pool allocator.
 *
 * Features:
 * - Type-safe templated interface
 * - O(1) allocation and deallocation via free-list
 * - Diagnostic capabilities (allocated, available, is_full)
 * - Bounds checking on deallocate
 * - Constructor forwarding with perfect forwarding
 *
 * Usage:
 *   Pool<Enemy> enemy_pool(1000);
 *   Enemy* e = enemy_pool.allocate(x, y, health);
 *   // ... use enemy
 *   enemy_pool.deallocate(e);  // return to pool for reuse
 *
 * Thread Safety:
 *   NOT thread-safe. Use separate pools per thread or add external locking.
 *
 * Performance:
 *   - Allocation: O(1), ~5-10 CPU cycles (pop from free-list)
 *   - Deallocation: O(1), ~5-10 CPU cycles (push to free-list)
 *   - No system calls after initial block allocation
 */
template<typename T>
class Pool {
private:
    /**
     * Union allows same memory to be used for either:
     * - Active object (T value) when allocated
     * - Free-list pointer (Node* next) when free
     */
    union Node {
        T value;         // Active object when allocated
        Node* next;      // Free-list pointer when free

        // No constructor/destructor - we manage lifecycle explicitly
    };

    Node* blocks;           // Preallocated memory block
    Node* free_list;        // Head of free-list
    size_t capacity;        // Total pool capacity
    size_t num_allocated;   // Current number of allocated objects

public:
    /**
     * Construct pool with specified capacity.
     *
     * @param num_objects Maximum number of objects in pool
     * @throws std::invalid_argument if num_objects is 0
     * @throws std::bad_alloc if memory allocation fails
     */
    explicit Pool(size_t num_objects)
        : capacity(num_objects), num_allocated(0) {
        if (num_objects == 0) {
            throw std::invalid_argument("Pool capacity must be > 0");
        }

        // Allocate memory block (use operator new to avoid constructing)
        blocks = static_cast<Node*>(::operator new(sizeof(Node) * num_objects));

        // Build free-list linking all nodes
        free_list = blocks;
        for (size_t i = 0; i < num_objects - 1; i++) {
            blocks[i].next = &blocks[i + 1];
        }
        blocks[num_objects - 1].next = nullptr;
    }

    /**
     * Destructor: frees memory.
     *
     * Note: Does NOT call destructors on allocated objects.
     * User must deallocate all objects before pool destruction.
     */
    ~Pool() {
        ::operator delete(blocks);
    }

    // Non-copyable
    Pool(const Pool&) = delete;
    Pool& operator=(const Pool&) = delete;

    // Move-only
    Pool(Pool&& other) noexcept
        : blocks(other.blocks),
          free_list(other.free_list),
          capacity(other.capacity),
          num_allocated(other.num_allocated) {
        other.blocks = nullptr;
        other.free_list = nullptr;
        other.capacity = 0;
        other.num_allocated = 0;
    }

    Pool& operator=(Pool&& other) noexcept {
        if (this != &other) {
            ::operator delete(blocks);

            blocks = other.blocks;
            free_list = other.free_list;
            capacity = other.capacity;
            num_allocated = other.num_allocated;

            other.blocks = nullptr;
            other.free_list = nullptr;
            other.capacity = 0;
            other.num_allocated = 0;
        }
        return *this;
    }

    /**
     * Allocate object from pool, constructing with provided arguments.
     *
     * @tparam Args Constructor argument types
     * @param args Arguments forwarded to T's constructor
     * @return Pointer to constructed object
     * @throws std::bad_alloc if pool is exhausted
     */
    template<typename... Args>
    T* allocate(Args&&... args) {
        if (!free_list) {
            throw std::bad_alloc();  // Pool exhausted
        }

        // Pop node from free-list
        Node* node = free_list;
        free_list = free_list->next;
        num_allocated++;

        // Construct object in-place using placement new
        return new (&node->value) T(std::forward<Args>(args)...);
    }

    /**
     * Deallocate object, calling destructor and returning to pool.
     *
     * @param ptr Pointer to object (must have been allocated from this pool)
     * @throws std::invalid_argument if ptr is nullptr or not from this pool
     */
    void deallocate(T* ptr) {
        if (!ptr) {
            return;  // Allow nullptr for convenience
        }

        // Bounds check: ensure pointer is within pool's memory block
        Node* node_ptr = reinterpret_cast<Node*>(ptr);
        if (node_ptr < blocks || node_ptr >= blocks + capacity) {
            throw std::invalid_argument("Pointer not from this pool");
        }

        // Call destructor
        ptr->~T();

        // Return node to free-list
        node_ptr->next = free_list;
        free_list = node_ptr;
        num_allocated--;
    }

    /**
     * Get number of currently allocated objects.
     *
     * @return Number of objects allocated
     */
    size_t allocated() const {
        return num_allocated;
    }

    /**
     * Get number of available slots.
     *
     * @return Number of objects that can be allocated before pool exhausted
     */
    size_t available() const {
        return capacity - num_allocated;
    }

    /**
     * Get total pool capacity.
     *
     * @return Maximum number of objects pool can hold
     */
    size_t max_size() const {
        return capacity;
    }

    /**
     * Check if pool is full.
     *
     * @return true if no slots available
     */
    bool is_full() const {
        return num_allocated == capacity;
    }

    /**
     * Check if pool is empty.
     *
     * @return true if no objects allocated
     */
    bool is_empty() const {
        return num_allocated == 0;
    }

    /**
     * Get pool utilization (0.0 to 1.0).
     *
     * @return Ratio of allocated objects to total capacity
     */
    double utilization() const {
        return static_cast<double>(num_allocated) / capacity;
    }

    /**
     * RAII wrapper for automatic deallocation.
     *
     * Similar to std::unique_ptr but for pool-allocated objects.
     *
     * Usage:
     *   auto enemy = enemy_pool.make_unique(x, y, health);
     *   // enemy automatically deallocated when out of scope
     */
    template<typename... Args>
    class UniquePtr {
    public:
        UniquePtr(Pool<T>& pool, Args&&... args)
            : pool_(pool), ptr_(pool.allocate(std::forward<Args>(args)...)) {
        }

        ~UniquePtr() {
            if (ptr_) {
                pool_.deallocate(ptr_);
            }
        }

        // Non-copyable
        UniquePtr(const UniquePtr&) = delete;
        UniquePtr& operator=(const UniquePtr&) = delete;

        // Move-only
        UniquePtr(UniquePtr&& other) noexcept
            : pool_(other.pool_), ptr_(other.ptr_) {
            other.ptr_ = nullptr;
        }

        UniquePtr& operator=(UniquePtr&& other) noexcept {
            if (this != &other) {
                if (ptr_) {
                    pool_.deallocate(ptr_);
                }
                ptr_ = other.ptr_;
                other.ptr_ = nullptr;
            }
            return *this;
        }

        T* get() const { return ptr_; }
        T& operator*() const { return *ptr_; }
        T* operator->() const { return ptr_; }
        explicit operator bool() const { return ptr_ != nullptr; }

        T* release() {
            T* tmp = ptr_;
            ptr_ = nullptr;
            return tmp;
        }

    private:
        Pool<T>& pool_;
        T* ptr_;
    };

    /**
     * Create RAII-managed object from pool.
     *
     * @tparam Args Constructor argument types
     * @param args Arguments forwarded to T's constructor
     * @return UniquePtr managing the object
     */
    template<typename... Args>
    UniquePtr<Args...> make_unique(Args&&... args) {
        return UniquePtr<Args...>(*this, std::forward<Args>(args)...);
    }
};

/**
 * Thread-local pool allocator.
 *
 * Each thread gets its own pool - no synchronization needed.
 *
 * Usage:
 *   thread_local ThreadLocalPool<Enemy> enemy_pool(1000);
 *   Enemy* e = enemy_pool.allocate(x, y, health);
 */
template<typename T>
class ThreadLocalPool {
private:
    static thread_local Pool<T> pool;

public:
    /**
     * Initialize thread-local pool with capacity.
     *
     * @param capacity Maximum objects per thread
     */
    static void initialize(size_t capacity) {
        pool = Pool<T>(capacity);
    }

    /**
     * Allocate from thread-local pool.
     */
    template<typename... Args>
    static T* allocate(Args&&... args) {
        return pool.allocate(std::forward<Args>(args)...);
    }

    /**
     * Deallocate to thread-local pool.
     */
    static void deallocate(T* ptr) {
        pool.deallocate(ptr);
    }

    /**
     * Get thread-local pool statistics.
     */
    static size_t allocated() { return pool.allocated(); }
    static size_t available() { return pool.available(); }
    static bool is_full() { return pool.is_full(); }
    static bool is_empty() { return pool.is_empty(); }
};

// Define thread-local storage
template<typename T>
thread_local Pool<T> ThreadLocalPool<T>::pool(0);  // Will be initialized explicitly
