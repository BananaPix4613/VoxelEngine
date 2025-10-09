#pragma once
#include "platform/Threading.h"
#include <memory>
#include <vector>
#include <queue>
#include <array>
#include <atomic>
#include <cstddef>

namespace VoxelEngine
{

	namespace FastVoxel
	{

		// Forward declarations
		//class CacheNode;
		struct Voxel;
		struct PackedFace;

		// Object Pool - Generic thread-safe pool allocator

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
			ObjectPool(size_t initialCapacity = 1024, size_t blockSize = 1024, size_t maxBlocks = 1024)
				: blockSize(blockSize), maxBlocks(maxBlocks)
			{
				expandPool(initialCapacity);
			}

			// Allocate object from pool
			T* allocate()
			{
				LockGuard lock(poolMutex);

				if (freeList.empty())
				{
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

			// Return object to pool
			void deallocate(T* obj)
			{
				if (!obj) return;

				LockGuard lock(poolMutex);
				
				// For vectors, just clear them
				if constexpr (std::is_same_v<T, std::vector<Voxel>>)
				{
					obj->clear();
				}
				else
				{
					*obj = T(); // Reset object for other types
				}

				freeList.push(obj);
				currentlyUsed.FetchSub(1);
			}

			// Batch allocation
			std::vector<T*> allocateBatch(size_t count)
			{
				LockGuard lock(poolMutex);
				std::vector<T*> batch;
				batch.reserve(count);

				// Ensure we have enough free objects
				if (freeList.size() < count)
				{
					expandPool(count - freeList.size() + blockSize);
				}

				for (size_t i = 0; i < count && !freeList.empty(); ++i)
				{
					batch.push_back(freeList.front());
					freeList.pop();
				}

				currentlyUsed.FetchAdd(batch.size());
				size_t used = currentlyUsed.Load();
				size_t peak = peakUsed.Load();
				while (used > peak && !peakUsed.CompareExchange(peak, used));

				return batch;
			}

			// Statistics
			size_t getTotalAllocated() const { return totalAllocated.Load(); }
			size_t getCurrentlyUsed() const { return currentlyUsed.Load(); }
			size_t getPeakUsed() const { return peakUsed.Load(); }
			size_t getAvailable() const
			{
				LockGuard lock(poolMutex);
				return freeList.size();
			}

		private:
			void expandPool(size_t additionalCapacity)
			{
				if (blocks.size() >= maxBlocks) return;

				blocks.emplace_back(additionalCapacity);
				Block& block = blocks.back();

				for (size_t i = 0; i < block.capacity; ++i)
				{
					freeList.push(&block.data[i]);
				}

				totalAllocated.FetchAdd(additionalCapacity);
			}
		};

		// Voxel Memory Manager - Centralized memory management for voxel system

		class VoxelMemoryManager
		{
		public:
			// Pool sizes configuration
			struct PoolConfig
			{
				size_t nodePoolInitial = 128;
				size_t nodePoolBlockSize = 64;
				size_t cachePoolInitial = 1024;
				size_t cachePoolBlockSize = 256;
				size_t facePoolInitial = 4096;
				size_t facePoolBlockSize = 1024;
				size_t vectorPoolSizes[4] = { 1000, 10000, 100000, 1000000 }; // Different cache sizes
			};

		private:
			PoolConfig config;

			// Object pools
			//std::unique_ptr<ObjectPool<CacheNode>> nodePool;
			std::array<std::unique_ptr<ObjectPool<std::vector<Voxel>>>, 4> cachePoolsBySize;
			std::unique_ptr<ObjectPool<std::vector<PackedFace>>> facePool;

			// Large allocation tracking for defragmentation
			struct LargeAllocation
			{
				void* ptr;
				size_t size;
				std::chrono::steady_clock::time_point lastAccess;
			};
			std::vector<LargeAllocation> largeAllocations;
			mutable Mutex largeAllocMutex;

			// Memory statistics
			Atomic<size_t> totalMemoryUsed{ 0 };
			Atomic<size_t> totalAllocations{ 0 };
			Atomic<size_t> totalDeallocations{ 0 };
			Atomic<size_t> fragmentationCount{ 0 };

			// Defragmentation control
			Atomic<bool> defragmentationInProgress{ false };
			std::chrono::steady_clock::time_point lastDefrag;

		public:
			VoxelMemoryManager(const PoolConfig& cfg = PoolConfig());
			~VoxelMemoryManager();

			// Node Allocation
			//CacheNode* allocateNode();
			//void deallocateNode(CacheNode* node);
			//std::vector<CacheNode*> allocateNodes(size_t count);

			// Cache Vector Allocation
			std::vector<Voxel>* allocateCache(size_t approximateSize);
			void deallocateCache(std::vector<Voxel>* cache);

			// Face Vector Allocation
			std::vector<PackedFace>* allocateFaceBuffer();
			void deallocateFaceBuffer(std::vector<PackedFace>* buffer);

			// Large Allocation Management
			void* allocateLarge(size_t size);
			void deallocateLarge(void* ptr);
			void trackLargeAllocation(void* ptr, size_t size);

			// Pool Management
			
			// Pre-warm pools with expected usage
			void prewarmPools(size_t expectedNodes, size_t expectedCaches, size_t expectedFaces);

			// Compact and defragment pools
			void defragmentPools();

			// Check if defragmentation is needed
			bool needsDefragmentation() const;

			// Clear all pools (for shutdown or reset)
			void clearAllPools();

			// Statistics & Monitoring
			struct MemoryStats
			{
				size_t totalMemoryUsed;
				size_t nodePoolUsed;
				size_t cachePoolUsed;
				size_t facePoolUsed;
				size_t largeAllocationsSize;
				size_t fragmentationRatio; // 0-100%

				// Pool-specific stats
				size_t nodesAllocated;
				size_t nodesInUse;
				size_t cachesAllocated;
				size_t cachesInUse;
				size_t facesAllocated;
				size_t facesInUse;

				// Performance metrics
				size_t allocationsPerSecond;
				size_t deallocationsPerSecond;
				double averageAllocationTime; // microseconds
			};

			MemoryStats getStats() const;
			void logMemoryReport() const;

			// Configuration
			const PoolConfig& getConfig() const { return config; }
			void updateConfig(const PoolConfig& newConfig);

			// Memory Pressure Handling
			enum class MemoryPressure
			{
				NORMAL,
				MODERATE,
				HIGH,
				CRITICAL
			};

			MemoryPressure getMemoryPressure() const;
			void handleMemoryPressure(MemoryPressure pressure);

			// Cache Line Optimization
			// Ensure allocations are cache-line aligned (64 bytes typical)
			static constexpr size_t CACHE_LINE_SIZE = 64;

			template<typename T>
			T* allocateAligned(size_t count = 1)
			{
				size_t size = sizeof(T) * count;
				size_t alignedSize = (size + CACHE_LINE_SIZE - 1) & ~(CACHE_LINE_SIZE - 1);
				void* ptr = _aligned_malloc(CACHE_LINE_SIZE, alignedSize);

				if (ptr)
				{
					totalMemoryUsed.FetchAdd(alignedSize);
					trackLargeAllocation(ptr, alignedSize);
				}

				return static_cast<T*>(ptr);
			}

			template<typename T>
			void deallocateAligned(T* ptr, size_t count = 1)
			{
				if (!ptr) return;

				size_t size = sizeof(T) * count;
				size_t alignedSize = (size + CACHE_LINE_SIZE - 1) & ~(CACHE_LINE_SIZE - 1);
				totalMemoryUsed.FetchSub(alignedSize);

				std::free(ptr);
			}

		private:
			// Helper to determine pool index based on cache size
			size_t getCachePoolIndex(size_t size) const;

			// Background defragmentation worker
			void defragmentationWorker();
		};

		// Memory Utilities

		// RAII wrapper for pool allocations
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

			// Disable copy
			PoolPtr(const PoolPtr&) = delete;
			PoolPtr& operator=(const PoolPtr&) = delete;
		};

		// Convenience typedef
		//using CacheNodePtr = PoolPtr<CacheNode>;
		using VoxelCachePtr = PoolPtr<std::vector<Voxel>>;
		using FaceBufferPtr = PoolPtr<std::vector<PackedFace>>;

	} // namespace FastVoxel

} // namespace VoxelEngine