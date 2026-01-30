#pragma once
#include "EngineMath.h"
#include "platform/Threading.h"
#include <memory>
#include <vector>
#include <queue>
#include <atomic>
#include <cstddef>
#include <iostream>
#include <PackedFaceFormat.h>

/**
 * VoxelMemoryManager.h
 * 
 * POOL-BASED MEMORY ALLOCATION
 * 
 * Purpose: Fast allocation/deallocation for voxel system objects
 * 
 * Philosophy: "Just smash straight through data unconditionally"
 * - Simple pool allocation (no defragmentation)
 * - Pre-allocated blocks for common sizes
 * - Thread-safe free lists
 * - No complex memory tracking
 * 
 * Managed Objects:
 * - Voxel caches (1M voxel vectors)
 * - Face buffers (PackedFace vectors)
 * - Temporary working buffers
 */

namespace VoxelEngine
{

	namespace FastVoxel
	{

		using namespace Core;

		//=============================================================================
		// OBJECT POOL - GENERIC ALLOCATOR
		//=============================================================================

		/**
		 * Thread-safe object pool
		 * 
		 * Design:
		 * - Pre-allocate blocks of T objects
		 * - Maintain free list of available objects
		 * - O(1) allocation and deallocation
		 * - Expands automatically when free list empty
		 * 
		 * Thread Safety:
		 * - Mutex protects free list and block creation
		 * - Lock contention minimal (allocation is rare)
		 */
		template<typename T>
		class ObjectPool
		{
		private:
			struct Block
			{
				std::unique_ptr<T[]> data;
				size_t capacity;

				Block(size_t cap) : data(std::make_unique<T[]>(cap)), capacity(cap) {}
			};

			std::vector<Block> blocks;
			std::queue<T*> freeList;
			mutable Mutex poolMutex;

			// Statistics
			Atomic<size_t> totalAllocated{ 0 };
			Atomic<size_t> currentlyUsed{ 0 };
			Atomic<size_t> peakUsed{ 0 };

			// Configuration
			size_t blockSize;
			size_t maxBlocks;

		public:
			/**
			 * Create object pool
			 * 
			 * @param initialCapacity Initial number of objects
			 * @param blockSize Objects to allocate when expanding
			 * @param maxBlocks Maximum number of blocks (memory limit)
			 */
			ObjectPool(size_t initialCapacity = 1024,
					   size_t blockSize = 1024,
					   size_t maxBlocks = 1024)
				: blockSize(blockSize), maxBlocks(maxBlocks)
			{
				expandPool(initialCapacity);
			}

			~ObjectPool()
			{
				size_t stillInUse = currentlyUsed.Load();
				if (stillInUse > 0)
				{
					std::cerr << "WARNING: ObjectPool destroyed with "
						<< stillInUse << " objects still allocated!" << std::endl;
#ifdef _DEBUG
					assert(stillInUse == 0 && "Memory leak detected!");
#endif
				}
				// Blocks are automatically cleaned up via unique_ptr
			}

			/**
			 * Public interface for pool reset
			 * 
			 * Automatically picks correct overload
			 */
			void reset(T* obj)
			{
				resetImpl(obj, 0);  // int->int preferred over int->long
			}

			/**
			 * Allocate object from pool
			 * 
			 * Returns: Pointer to object (caller owns, must deallocate)
			 * Returns: nullptr if pool is full
			 * 
			 * Thread-safe
			 */
			T* allocate()
			{
				LockGuard lock(poolMutex);

				// Expand pool if empty
				if (freeList.empty())
				{
					if (blocks.size() >= maxBlocks)
					{
#ifdef _DEBUG
						assert(false && "Pool exhausted - increase pool size!");
#endif
						std::cerr << "ERROR: Pool exhausted!" << std::endl;
						return nullptr;
					}
					expandPool(blockSize);
				}

				if (!freeList.empty())
				{
					T* obj = freeList.front();
					freeList.pop();

					size_t used = currentlyUsed.FetchAdd(1) + 1;
					size_t peak = peakUsed.Load();
					while (used > peak && !peakUsed.CompareExchange(peak, used));

					return obj;
				}

				return nullptr;
			}

			/**
			 * Return object to pool
			 * 
			 * Object is reset to default state
			 * Thread-safe
			 */
			void deallocate(T* obj)
			{
				if (!obj) return;
				LockGuard lock(poolMutex);
				reset(obj);  // Automatically picks right overload
				freeList.push(obj);
				currentlyUsed.FetchSub(1);
			}

			// Statistics
			size_t getTotalAllocated() const { return totalAllocated.Load(); }
			size_t getCurrentlyUsed() const { return currentlyUsed.Load(); }
			size_t getPeakUsed() const { return peakUsed.Load(); }
			size_t getAvailableCount() const
			{
				LockGuard lock(poolMutex);
				return freeList.size();
			}

		private:
			/**
			 * SFINAE helper: Primary overload for types with clear()
			 */
			template<typename U = T>
			auto resetImpl(U* obj, int) -> decltype(obj->clear(), void())
			{
				obj->clear();
			}

			/**
			 * SFINAE helper: Fallback for types without clear()
			 */
			template<typename U = T>
			auto resetImpl(U* obj, long)
			{
				*obj = U();
			}

			/**
			 * Expand pool by creating new block
			 */
			void expandPool(size_t count)
			{
				Block block(count);

				// Add all objects to free list
				for (size_t i = 0; i < count; ++i)
				{
					freeList.push(&block.data[i]);
				}

				totalAllocated.FetchAdd(count);
				blocks.push_back(std::move(block));
			}
		};

		//=============================================================================
		// VOXEL MEMORY MANAGER
		//=============================================================================

		/**
		 * Central memory manager for voxel system
		 * 
		 * Manages pools for:
		 * - Voxel caches (1M voxel limit per node)
		 * - Face buffers (for greedy meshing)
		 * 
		 * Does NOT manage:
		 * - Individual voxels (too small, use vectors)
		 * - GPU memory (handled by bgfx)
		 * - Temporary stack allocations
		 */
		class VoxelMemoryManager
		{
		public:
			struct PoolConfig
			{
				// Cache vector pool
				size_t cachePoolInitialSize = 100;
				size_t cachePoolBlockSize = 50;
				size_t cachePoolMaxBlocks = 1000;

				// Face buffer pool
				size_t facePoolInitialSize = 100;
				size_t facePoolBlockSize = 50;
				size_t facePoolMaxBlocks = 1000;
			};

		private:
			PoolConfig config;

			// Object pools
			std::unique_ptr<ObjectPool<std::vector<Voxel>>> cachePool;
			std::unique_ptr<ObjectPool<std::vector<PackedFace>>> facePool;

			// Memory statistics
			Atomic<size_t> totalMemoryUsed{ 0 };
			Atomic<size_t> totalAllocations{ 0 };
			Atomic<size_t> totalDeallocations{ 0 };

			// Memory budget
			size_t memoryBudget = 0;  // 0 = unlimited

			// Cache line size for alignment
			static constexpr size_t CACHE_LINE_SIZE = 64;

		public:
			VoxelMemoryManager(const PoolConfig& cfg = PoolConfig());
			~VoxelMemoryManager() = default;

			//=====================================================================
			// CACHE VECTOR ALLOCATION (For CacheNode)
			//=====================================================================

			/**
			 * Allocate voxel cache vector
			 * 
			 * Used by: CacheNode for storing up to 1M voxels
			 * 
			 * Returns: Empty vector from pool
			 * Capacity: Undefined (will grow as voxels added)
			 * 
			 * Must call: deallocateCache() when done
			 */
			std::vector<Voxel>* allocateCache();

			/**
			 * Return cache vector to pool
			 * 
			 * Vector is cleared but capacity preserved
			 * This reduces reallocations on reuse
			 */
			void deallocateCache(std::vector<Voxel>* cache);

			//=====================================================================
			// FACE BUFFER ALLOCATION (For Greedy Meshing)
			//=====================================================================

			/**
			 * Allocate face buffer
			 * 
			 * Used by: Face extraction and mesh generation
			 * 
			 * Returns: Empty PackedFace vector from pool
			 */
			std::vector<PackedFace>* allocateFaceBuffer();

			/**
			 * Return face buffer to pool
			 */
			void deallocateFaceBuffer(std::vector<PackedFace>* buffer);

			//=====================================================================
			// CACHE-ALIGNED ALLOCATION (For SIMD Operations)
			//=====================================================================

			/**
			 * Allocate cache-aligned memory
			 * 
			 * Used for: SIMD-optimized data structures
			 * Alignment: 64 bytes (typical cache line size)
			 * 
			 * Note: Currently not used, but available for future optimizations
			 */
			template<typename T>
			T* allocateAligned(size_t count = 1)
			{
				size_t size = sizeof(T) * count;
				size_t alignedSize = (size + CACHE_LINE_SIZE - 1) & ~(CACHE_LINE_SIZE - 1);

				void* ptr = nullptr;
#if defined(_MSC_VER)
				ptr = _aligned_malloc(alignedSize, CACHE_LINE_SIZE);
#else
				if (posix_memalign(&ptr, CACHE_LINE_SIZE, alignedSize) != 0)
				{
					ptr = nullptr;
				}
#endif

				if (ptr)
				{
					totalMemoryUsed.FetchAdd(alignedSize);
				}

				return static_cast<T*>(ptr);
			}

			/**
			 * Free cache-aligned memory
			 */
			template<typename T>
			void deallocateAligned(T* ptr, size_t count = 1)
			{
				if (!ptr) return;

				size_t size = sizeof(T) * count;
				size_t alignedSize = (size + CACHE_LINE_SIZE - 1) & ~(CACHE_LINE_SIZE - 1);
				totalMemoryUsed.FetchSub(alignedSize);

#if defined(_MSC_VER)
				_aligned_free(ptr);
#else
				std::free(ptr);
#endif
			}

			//=====================================================================
			// POOL MANAGEMENT
			//=====================================================================
			
			/**
			 * Pre-warm pools with expected usage
			 * 
			 * Call before world generation to avoid allocation during runtime
			 * 
			 * @param expectedNodes Expected number of octree nodes
			 * @param expectedFaceBuffers Expected concurrent face extractions
			 */
			void prewarmPools(size_t expectedNodes, size_t expectedFaceBuffers);

			//=====================================================================
			// MEMORY BUDGET
			//=====================================================================

			void setMemoryBudget(size_t bytes) { memoryBudget = bytes; }

			/**
			 * Check to see if total memory used is within budget
			 */
			bool isWithinBudget() const
			{
				if (memoryBudget == 0) return true;
				return totalMemoryUsed.Load() < memoryBudget;
			}

			//=====================================================================
			// STATISTICS
			//=====================================================================

			struct MemoryStats
			{
				// Pool statistics
				size_t cachePoolTotal;
				size_t cachePoolUsed;
				size_t cachePoolAvailable;

				size_t facePoolTotal;
				size_t facePoolUsed;
				size_t facePoolAvailable;

				// Overall statistics
				size_t totalAllocations;
				size_t totalDeallocations;
				size_t totalMemoryUsed;

				// Memory usage estimates (bytes)
				size_t estimatedCacheMemory;
				size_t estimatedFaceMemory;
			};

			MemoryStats getStats() const;

			/**
			 * Print memory statistics
			 */
			void logStats() const;

			/**
			 * Reset statistics
			 */
			void resetStats();
		};

		//=============================================================================
		// RAII WRAPPER FOR POOL ALLOCATIONS
		//=============================================================================

		/**
		 * Smart pointer for pool-allocated objects
		 * 
		 * Ensures automatic deallocation when scope exits
		 * Similar to std::unique_ptr but for pool allocations
		 * 
		 * Usage:
		 *   PoolPtr<std::vector<Voxel>> cache(
		 *	     manager->allocateCache(),
		 *       manager,
		 *       &VoxelMemoryManager::deallocateCache
		 *   );
		 */
		template<typename T>
		class PoolPtr
		{
		private:
			T* ptr;
			VoxelMemoryManager* manager;
			void (VoxelMemoryManager::* deallocFunc)(T*);

		public:
			PoolPtr(T* p, VoxelMemoryManager* m, void (VoxelMemoryManager::* dealloc)(T*))
				: ptr(p), manager(m), deallocFunc(dealloc) {}

			PoolPtr(PoolPtr&& other) noexcept
				: ptr(other.ptr), manager(other.manager), deallocFunc(other.deallocFunc)
			{
				other.ptr = nullptr;
				other.manager = nullptr;
				other.deallocFunc = nullptr;
			}

			~PoolPtr()
			{
				if (ptr && manager && deallocFunc)
				{
					(manager->*deallocFunc)(ptr);
				}
			}

			T* get() { return ptr; }
			const T* get() const { return ptr; }
			T* operator->() { return ptr; }
			const T* operator->() { return ptr; }
			T& operator*() { return *ptr; }
			const T& operator*() { return *ptr; }

			T* release()
			{
				T* p = ptr;
				ptr = nullptr;
				return p;
			}

			explicit operator bool() const
			{
				return ptr != nullptr;
			}

			// Disable copy
			PoolPtr(const PoolPtr&) = delete;
			PoolPtr& operator=(const PoolPtr&) = delete;

			// Move operator
			PoolPtr& operator=(PoolPtr&& other) noexcept
			{
				if (this != &other)
				{
					// Clean up current resource
					if (ptr && manager && deallocFunc)
					{
						(manager->*deallocFunc)(ptr);
					}

					// Transfer ownership
					ptr = other.ptr;
					manager = other.manager;
					deallocFunc = other.deallocFunc;

					// Null out moved-from object
					other.ptr = nullptr;
					other.manager = nullptr;
					other.deallocFunc = nullptr;
				}

				return *this;
			}
		};

		// Convenience typedefs
		using VoxelCachePtr = PoolPtr<std::vector<Voxel>>;
		using FaceBufferPtr = PoolPtr<std::vector<PackedFace>>;

	} // namespace FastVoxel

} // namespace VoxelEngine