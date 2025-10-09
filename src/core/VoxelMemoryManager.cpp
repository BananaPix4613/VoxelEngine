#include "VoxelMemoryManager.h"
#include "FastVoxelStorage.h"
#include "PackedFaceFormat.h"
#include <chrono>
#include <cstring>
#include <iostream>
#include <algorithm>

namespace VoxelEngine
{

	namespace FastVoxel
	{

		// VoxelMemoryManager Implementation

		VoxelMemoryManager::VoxelMemoryManager(const PoolConfig& cfg)
			: config(cfg)
		{
			// Initialize object pools with configured sizes
			//nodePool = std::make_unique<ObjectPool<CacheNode>>(
			//	config.nodePoolInitial,
			//	config.nodePoolBlockSize,
			//	1024  // max blocks
			//);

			// Initialize cache pools for different sizes
			for (size_t i = 0; i < 4; ++i)
			{
				cachePoolsBySize[i] = std::make_unique<ObjectPool<std::vector<Voxel>>>(
					config.cachePoolInitial / 4,  // Distribute initial capacity
					config.cachePoolBlockSize / 4,
					256  // max blocks per size
				);
			}

			facePool = std::make_unique<ObjectPool<std::vector<PackedFace>>>(
				config.facePoolInitial,
				config.facePoolBlockSize,
				512  // max blocks
			);

			lastDefrag = std::chrono::steady_clock::now();
		}

		VoxelMemoryManager::~VoxelMemoryManager()
		{
			clearAllPools();
		}

		// Node Allocation

//		CacheNode* VoxelMemoryManager::allocateNode()
//		{
//			totalAllocations.FetchAdd(1);
//			CacheNode* node = nodePool->allocate();
//
//			if (node)
//			{
//				// Pre-touch memory for better cache performance
//				std::memset(node, 0, sizeof(CacheNode));
//			}
//
//			return node;
//		}
//
//		void VoxelMemoryManager::deallocateNode(CacheNode* node)
//		{
//			if (!node) return;
//
//			totalDeallocations.FetchAdd(1);
//			nodePool->deallocate(node);
//		}
//
//		std::vector<CacheNode*> VoxelMemoryManager::allocateNodes(size_t count)
//		{
//			auto nodes = nodePool->allocateBatch(count);
//			totalAllocations.FetchAdd(count);
//
//			// Pre-touch memory in parallel for large allocations
//			if (count > 16)
//			{
//#pragma omp parallel for
//				for (size_t i = 0; i < nodes.size(); ++i)
//				{
//					if (nodes[i])
//					{
//						std::memset(nodes[i], 0, sizeof(CacheNode));
//					}
//				}
//			}
//			else
//			{
//				for (auto* node : nodes)
//				{
//					if (node)
//					{
//						std::memset(node, 0, sizeof(CacheNode));
//					}
//				}
//			}
//
//			return nodes;
//		}

		// Cache Vector Allocation

		std::vector<Voxel>* VoxelMemoryManager::allocateCache(size_t approximateSize)
		{
			size_t poolIndex = getCachePoolIndex(approximateSize);
			if (poolIndex >= cachePoolsBySize.size())
			{
				// Use malloc for large allocation
				void* ptr = std::malloc(sizeof(std::vector<Voxel>));
				if (!ptr) return nullptr;

				// Use placement new to construct the vector in the malloc'd memory
				auto* cache = new (ptr) std::vector<Voxel>();
				cache->reserve(approximateSize);

				// Track the allocation
				trackLargeAllocation(ptr, sizeof(std::vector<Voxel>) + approximateSize * sizeof(Voxel));
				totalAllocations.FetchAdd(1);

				return cache;
			}

			auto* cache = cachePoolsBySize[poolIndex]->allocate();
			if (cache)
			{
				cache->clear();
				cache->reserve(config.vectorPoolSizes[poolIndex]);
				totalAllocations.FetchAdd(1);
			}

			return cache;
		}

		void VoxelMemoryManager::deallocateCache(std::vector<Voxel>* cache)
		{
			if (!cache) return;

			void* ptr = static_cast<void*>(cache);

			// Check if this is a large allocation by looking in tracking list
			bool isLargeAlloc = false;
			{
				LockGuard lock(largeAllocMutex);
				auto it = std::find_if(largeAllocations.begin(), largeAllocations.end(),
									   [ptr](const LargeAllocation& alloc) { return alloc.ptr == ptr; });
				isLargeAlloc = (it != largeAllocations.end());
			}

			if (isLargeAlloc)
			{
				// Large allocation
				cache->~vector();
				deallocateLarge(ptr);
				totalDeallocations.FetchAdd(1);
			}
			else
			{
				// Pool allocation
				size_t size = cache->capacity();
				size_t poolIndex = getCachePoolIndex(size);

				// If capacity grew beyond pool sizes, find the original pool
				if (poolIndex >= cachePoolsBySize.size())
				{
					// Vector grew beyond pool size, but was allocated from a pool
					// Try to find which pool by checking initial reserve size
					poolIndex = 0;  // Default to smallest pool
				}

				cache->clear();
				cache->shrink_to_fit();
				cachePoolsBySize[poolIndex]->deallocate(cache);
				totalDeallocations.FetchAdd(1);
			}
		}

		// Face Vector Allocation

		std::vector<PackedFace>* VoxelMemoryManager::allocateFaceBuffer()
		{
			auto* buffer = facePool->allocate();
			if (buffer)
			{
				buffer->clear();
				buffer->reserve(1024);  // Default reservation
				totalAllocations.FetchAdd(1);
			}
			return buffer;
		}

		void VoxelMemoryManager::deallocateFaceBuffer(std::vector<PackedFace>* buffer)
		{
			if (!buffer) return;

			buffer->clear();
			buffer->shrink_to_fit();
			facePool->deallocate(buffer);
			totalDeallocations.FetchAdd(1);
		}

		// Large Allocation Management

		void* VoxelMemoryManager::allocateLarge(size_t size)
		{
			// Align to cache line
			size_t alignedSize = (size + CACHE_LINE_SIZE - 1) & ~(CACHE_LINE_SIZE - 1);
			void* ptr = _aligned_malloc(CACHE_LINE_SIZE, alignedSize);

			if (ptr)
			{
				trackLargeAllocation(ptr, alignedSize);
				totalMemoryUsed.FetchAdd(alignedSize);
				totalAllocations.FetchAdd(1);
			}

			return ptr;
		}

		void VoxelMemoryManager::deallocateLarge(void* ptr)
		{
			if (!ptr) return;

			LockGuard lock(largeAllocMutex);
			auto it = std::find_if(largeAllocations.begin(), largeAllocations.end(),
								   [ptr](const LargeAllocation& alloc) { return alloc.ptr == ptr; });

			if (it != largeAllocations.end())
			{
				totalMemoryUsed.FetchSub(it->size);
				largeAllocations.erase(it);
				totalDeallocations.FetchAdd(1);
			}

			std::free(ptr);
		}

		void VoxelMemoryManager::trackLargeAllocation(void* ptr, size_t size)
		{
			LockGuard lock(largeAllocMutex);
			largeAllocations.push_back({
				ptr,
				size,
				std::chrono::steady_clock::now()
									   });
			totalMemoryUsed.FetchAdd(size);
		}

		// Pool Management

		void VoxelMemoryManager::prewarmPools(size_t expectedNodes, size_t expectedCaches, size_t expectedFaces)
		{
			// Pre-allocate and immediately return objects to warm the pools
			/*if (expectedNodes > 0)
			{
				auto nodes = allocateNodes(expectedNodes);
				for (auto* node : nodes)
				{
					deallocateNode(node);
				}
			}*/

			if (expectedCaches > 0)
			{
				std::vector<std::vector<Voxel>*> caches;
				caches.reserve(expectedCaches);

				for (size_t i = 0; i < expectedCaches; ++i)
				{
					// Distribute across different size pools
					size_t size = config.vectorPoolSizes[i % 4];
					caches.push_back(allocateCache(size));
				}

				for (auto* cache : caches)
				{
					deallocateCache(cache);
				}
			}

			if (expectedFaces > 0)
			{
				std::vector<std::vector<PackedFace>*> faces;
				faces.reserve(expectedFaces);

				for (size_t i = 0; i < expectedFaces; ++i)
				{
					faces.push_back(allocateFaceBuffer());
				}

				for (auto* face : faces)
				{
					deallocateFaceBuffer(face);
				}
			}
		}

		void VoxelMemoryManager::defragmentPools()
		{
			if (defragmentationInProgress.Exchange(true))
			{
				return;  // Already in progress
			}

			auto now = std::chrono::steady_clock::now();
			auto elapsed = std::chrono::duration_cast<std::chrono::seconds>(now - lastDefrag);

			if (elapsed.count() < 60)  // Don't defragment more than once per minute
			{
				defragmentationInProgress = false;
				return;
			}

			// Remove old large allocations that haven't been accessed
			{
				LockGuard lock(largeAllocMutex);
				auto cutoffTime = now - std::chrono::minutes(5);

				largeAllocations.erase(
					std::remove_if(largeAllocations.begin(), largeAllocations.end(),
								   [cutoffTime](const LargeAllocation& alloc) {
									   return alloc.lastAccess < cutoffTime;
								   }),
					largeAllocations.end()
				);
			}

			fragmentationCount.Store(0);
			lastDefrag = now;
			defragmentationInProgress = false;
		}

		bool VoxelMemoryManager::needsDefragmentation() const
		{
			// Check various metrics to determine if defragmentation would help
			size_t totalAllocs = totalAllocations.Load();
			size_t totalDeallocs = totalDeallocations.Load();

			// High churn rate suggests fragmentation
			if (totalDeallocs > 0 && totalAllocs > totalDeallocs * 2)
			{
				return true;
			}

			// Check memory pressure
			return getMemoryPressure() >= MemoryPressure::HIGH;
		}

		void VoxelMemoryManager::clearAllPools()
		{
			// Clear all object pools
			//nodePool.reset();
			for (auto& pool : cachePoolsBySize)
			{
				pool.reset();
			}
			facePool.reset();

			// Clear large allocations
			{
				LockGuard lock(largeAllocMutex);
				for (const auto& alloc : largeAllocations)
				{
					std::free(alloc.ptr);
				}
				largeAllocations.clear();
			}

			totalMemoryUsed = 0;
			totalAllocations = 0;
			totalDeallocations = 0;
			fragmentationCount = 0;
		}

		// Statistics & Monitoring

		VoxelMemoryManager::MemoryStats VoxelMemoryManager::getStats() const
		{
			MemoryStats stats;

			stats.totalMemoryUsed = totalMemoryUsed.Load();

			// Calculate pool-specific stats
			//stats.nodePoolUsed = nodePool->getCurrentlyUsed() * sizeof(CacheNode);
			//stats.nodesAllocated = nodePool->getTotalAllocated();
			//stats.nodesInUse = nodePool->getCurrentlyUsed();

			stats.cachePoolUsed = 0;
			stats.cachesAllocated = 0;
			stats.cachesInUse = 0;

			for (size_t i = 0; i < cachePoolsBySize.size(); ++i)
			{
				const auto& pool = cachePoolsBySize[i];
				size_t sizePerCache = sizeof(std::vector<Voxel>) +
					config.vectorPoolSizes[i] * sizeof(Voxel);

				stats.cachePoolUsed += pool->getCurrentlyUsed() * sizePerCache;
				stats.cachesAllocated += pool->getTotalAllocated();
				stats.cachesInUse += pool->getCurrentlyUsed();
			}

			stats.facePoolUsed = facePool->getCurrentlyUsed() *
				(sizeof(std::vector<PackedFace>) + 1024 * sizeof(PackedFace));
			stats.facesAllocated = facePool->getTotalAllocated();
			stats.facesInUse = facePool->getCurrentlyUsed();

			// Large allocations
			{
				LockGuard lock(largeAllocMutex);
				stats.largeAllocationsSize = 0;
				for (const auto& alloc : largeAllocations)
				{
					stats.largeAllocationsSize += alloc.size;
				}
			}

			// Calculate fragmentation ratio
			size_t totalPossible = stats.nodesAllocated * sizeof(CacheNode) +
				stats.cachesAllocated * sizeof(Voxel) * 1000 +
				stats.facesAllocated * sizeof(PackedFace) * 1024;

			if (totalPossible > 0)
			{
				stats.fragmentationRatio = 100 * (1.0f -
												  static_cast<float>(stats.totalMemoryUsed) / totalPossible);
			}

			// Performance metrics
			static auto startTime = std::chrono::steady_clock::now();
			auto now = std::chrono::steady_clock::now();
			auto elapsed = std::chrono::duration_cast<std::chrono::seconds>(now - startTime);

			if (elapsed.count() > 0)
			{
				stats.allocationsPerSecond = totalAllocations.Load() / elapsed.count();
				stats.deallocationsPerSecond = totalDeallocations.Load() / elapsed.count();
			}

			return stats;
		}

		void VoxelMemoryManager::logMemoryReport() const
		{
			auto stats = getStats();

			std::cout << "=== Voxel Memory Manager Report ===" << std::endl;
			std::cout << "Total Memory Used: " << (stats.totalMemoryUsed / (1024 * 1024)) << " MB" << std::endl;
			std::cout << "Node Pool: " << stats.nodesInUse << "/" << stats.nodesAllocated
				<< " (" << (stats.nodePoolUsed / (1024 * 1024)) << " MB)" << std::endl;
			std::cout << "Cache Pool: " << stats.cachesInUse << "/" << stats.cachesAllocated
				<< " (" << (stats.cachePoolUsed / (1024 * 1024)) << " MB)" << std::endl;
			std::cout << "Face Pool: " << stats.facesInUse << "/" << stats.facesAllocated
				<< " (" << (stats.facePoolUsed / (1024 * 1024)) << " MB)" << std::endl;
			std::cout << "Large Allocations: " << (stats.largeAllocationsSize / (1024 * 1024)) << " MB" << std::endl;
			std::cout << "Fragmentation: " << stats.fragmentationRatio << "%" << std::endl;
			std::cout << "Alloc/Dealloc Rate: " << stats.allocationsPerSecond << "/"
				<< stats.deallocationsPerSecond << " per second" << std::endl;
			std::cout << "===================================" << std::endl;
		}

		// Configuration

		void VoxelMemoryManager::updateConfig(const PoolConfig& newConfig)
		{
			config = newConfig;
			// Note: Existing pools maintain their current configuration
			// New configuration applies to future expansions
		}

		// Memory Pressure Handling

		VoxelMemoryManager::MemoryPressure VoxelMemoryManager::getMemoryPressure() const
		{
			size_t memUsed = totalMemoryUsed.Load();

			// Define thresholds (these should be tuned to whatever system)
			constexpr size_t GB = 1024 * 1024 * 1024;

			if (memUsed < 1 * GB) return MemoryPressure::NORMAL;
			if (memUsed < 2 * GB) return MemoryPressure::MODERATE;
			if (memUsed < 4 * GB) return MemoryPressure::HIGH;
			return MemoryPressure::CRITICAL;
		}

		void VoxelMemoryManager::handleMemoryPressure(MemoryPressure pressure)
		{
			switch (pressure)
			{
				case MemoryPressure::MODERATE:
					// Start being more conservative with allocations
					break;

				case MemoryPressure::HIGH:
					// Trigger defragmentation
					defragmentPools();
					break;

				case MemoryPressure::CRITICAL:
					// Emergency measures - clear unused pools
					// This is drastic and should log warnings
					std::cerr << "CRITICAL MEMORY PRESSURE - Clearing pools!" << std::endl;
					clearAllPools();
					break;

				default:
					break;
			}
		}

		// Private Helpers

		size_t VoxelMemoryManager::getCachePoolIndex(size_t size) const
		{
			for (size_t i = 0; i < 4; ++i)
			{
				if (size <= config.vectorPoolSizes[i])
				{
					return i;
				}
			}
			return 4;  // Indicates need for large allocation
		}

		void VoxelMemoryManager::defragmentationWorker()
		{
			// Background thread for defragmentation
			// OPTIMIZATION NOTE: This should run at low priority

			while (!defragmentationInProgress.Load())
			{
				std::this_thread::sleep_for(std::chrono::minutes(1));

				if (needsDefragmentation())
				{
					defragmentPools();
				}
			}
		}

	} // namespace FastVoxel

} // namespace VoxelEngine