#include "VoxelMemoryManager.h"
#include <iostream>

/**
 * VoxelMemoryManager.cpp - Complete Implemenation Pseudocode
 * 
 * ARCHITECTURE OVERVIEW:
 * - Pool-based allocation for frequent objects
 * - Cache vector pools for 1M voxel nodes
 * - Face buffer pools for extraction
 * - Thread-safe with minimal locking
 * 
 * PHILOSOPHY: "Simple is fast"
 * - No defragmentation (adds complexity)
 * - Pre-allocated blocks
 * - O(1) allocation/deallocation
 */

namespace VoxelEngine
{

	namespace FastVoxel
	{

		//=============================================================================
		// VOXEL MEMORY MANAGER IMPLEMENTATION
		//=============================================================================

		/**
		 * Constructor
		 * Initialize all memory pools
		 */
		VoxelMemoryManager::VoxelMemoryManager(const PoolConfig& cfg)
			: config(cfg)
		{
			std::cout << "Initializing VoxelMemoryManager..." << std::endl;

			// STEP 1: Initialize cache vector pool
			// These store up to 1M voxels each (16MB per allocation)
			cachePool = std::make_unique<ObjectPool<std::vector<Voxel>>>(
				config.cachePoolInitialSize,
				config.cachePoolBlockSize,
				config.cachePoolMaxBlocks
			);

			std::cout << "  Cache pool: " << config.cachePoolInitialSize
				<< " initial vectors" << std::endl;

			// STEP 2: Initialize face buffer pool
			// These hold PackedFace arrays during extraction
			facePool = std::make_unique<ObjectPool<std::vector<PackedFace>>>(
				config.facePoolInitialSize,
				config.facePoolBlockSize,
				config.facePoolMaxBlocks
			);

			std::cout << "  Face pool: " << config.facePoolInitialSize
				<< "  initial buffers" << std::endl;

			std::cout << "VoxelMemoryManager initialized" << std::endl;
		}

		//-----------------------------------------------------------------------------
		// CACHE VECTOR ALLOCATION
		//-----------------------------------------------------------------------------

		/**
		 * Allocate voxel cache vector
		 * 
		 * USAGE: CacheNode uses this for storing up to 1M voxels
		 * 
		 * PERFORMANCE: O(1) from free list
		 * 
		 * THREAD SAFETY: Yes - pool handles locking
		 */
		std::vector<Voxel>* VoxelMemoryManager::allocateCache()
		{
			// Ensure allocation would be within memory budget
			if (memoryBudget > 0 && !isWithinBudget())
			{
				std::cerr << "ERROR: Would exceed memory budget!" << std::endl;
				return nullptr;
			}

			// Allocate cache
			std::vector<Voxel>* cache = cachePool->allocate();
			if (cache)
			{
				totalAllocations.FetchAdd(1);

				// Vector should be cleared by pool, but ensure it's empty
				if (!cache->empty())
				{
					std::cerr << "WARNING: Allocated cache not empty!" << std::endl;
					cache->clear();
				}

				// Reserve initial capacity to reduce reallocations
				// Start small, will grow as voxels are added
				cache->reserve(1024);
			}
			else
			{
				std::cerr << "ERROR: Cache pool exhausted!" << std::endl;
			}

			return cache;
		}

		/**
		 * Deallocate voxel cache vector
		 * 
		 * IMPORTANT: Vector is cleared but capacity is preserved
		 * This reduces reallocations on reuse
		 */
		void VoxelMemoryManager::deallocateCache(std::vector<Voxel>* cache)
		{
			if (!cache) return;
			totalDeallocations.FetchAdd(1);

			// Return to pool (pool will clear it)
			cachePool->deallocate(cache);
		}

		//-----------------------------------------------------------------------------
		// FACE BUFFER ALLOCATION
		//-----------------------------------------------------------------------------

		/**
		 * Allocate face buffer
		 * 
		 * USAGE: During face extraction and greedy meshing
		 * 
		 * PERFORMANCE: O(1) from free list
		 */
		std::vector<PackedFace>* VoxelMemoryManager::allocateFaceBuffer()
		{
			std::vector<PackedFace>* buffer = facePool->allocate();

			if (buffer)
			{
				totalAllocations.FetchAdd(1);

				// Ensure empty
				if (!buffer->empty())
				{
					buffer->clear();
				}

				// Reserve reasonable initial size for faces
				buffer->reserve(10000);
			}
			else
			{
				std::cerr << "ERROR: Face pool exhausted!" << std::endl;
			}

			return buffer;
		}

		/**
		 * Deallocate face buffer
		 */
		void VoxelMemoryManager::deallocateFaceBuffer(std::vector<PackedFace>* buffer)
		{
			if (!buffer) return;
			totalDeallocations.FetchAdd(1);

			// Return to pool
			facePool->deallocate(buffer);
		}

		//-----------------------------------------------------------------------------
		// POOL PREWARMING
		//-----------------------------------------------------------------------------

		/**
		 * Pre-warm pools with expected usage
		 * 
		 * PURPOSE: Avoid allocation during runtime
		 * 
		 * WHEN TO USE: Before world generation
		 * 
		 * ALGORITHM:
		 * 1. Allocate objects until pool reaches target size
		 * 2. Immediately deallocate (goes to free list)
		 * 3. Future allocations are now O(1) from free list
		 */
		void VoxelMemoryManager::prewarmPools(size_t expectedNodes,
											  size_t expectedFaceBuffers)
		{
			// Pools auto-expand on demand, but pre-warming reduces lock contention
			// during world generation

			std::cout << "Pre-warming memory pools..." << std::endl;

			// STEP 1: Prewarm cache pool
			std::cout << "  Pre-warming cache pool for " << expectedNodes << " nodes..." << std::endl;

			size_t currentCacheSize = cachePool->getTotalAllocated();
			size_t targetCacheSize = expectedNodes;

			std::vector<std::vector<Voxel>*> tempCaches;
			tempCaches.reserve(targetCacheSize - currentCacheSize);

			while (currentCacheSize < targetCacheSize)
			{
				auto* cache = allocateCache();
				if (!cache) break; // Pool full

				tempCaches.push_back(cache);
				currentCacheSize++;

				// Progress indicator every 100 allocations
				if (currentCacheSize % 100 == 0)
				{
					std::cout << "    " << currentCacheSize << "/" << targetCacheSize << "\r" << std::flush;
				}
			}

			// Deallocate all (returns to free list)
			for (auto* cache : tempCaches)
			{
				deallocateCache(cache);
			}

			std::cout << "    Cache pool pre-warmed: " << currentCacheSize << " vectors" << std::endl;

			// STEP 2: Prewarm face pool
			std::cout << "  Pre-warming face pool for " << expectedFaceBuffers << " buffers..." << std::endl;

			size_t currentFaceSize = facePool->getTotalAllocated();
			size_t targetFaceSize = expectedFaceBuffers;

			std::vector<std::vector<PackedFace>*> tempFaces;
			tempFaces.reserve(targetFaceSize - currentFaceSize);

			while (currentFaceSize < targetFaceSize)
			{
				auto* buffer = allocateFaceBuffer();
				if (!buffer) break;

				tempFaces.push_back(buffer);
				currentFaceSize++;
			}

			for (auto* buffer : tempFaces)
			{
				deallocateFaceBuffer(buffer);
			}

			std::cout << "    Face pool pre-warmed: " << currentFaceSize << " buffers" << std::endl;
			std::cout << "Pool pre-warming complete" << std::endl;
		}

		//-----------------------------------------------------------------------------
		// STATISTICS
		//-----------------------------------------------------------------------------

		/**
		 * Get memory statistics
		 * 
		 * RETURNS: Comprehensive stats about pool usage
		 */
		VoxelMemoryManager::MemoryStats VoxelMemoryManager::getStats() const
		{
			MemoryStats stats;

			// Cache pool statistics
			stats.cachePoolTotal = cachePool->getTotalAllocated();
			stats.cachePoolUsed = cachePool->getCurrentlyUsed();
			stats.cachePoolAvailable = cachePool->getAvailableCount();

			// Face pool statistics
			stats.facePoolTotal = facePool->getTotalAllocated();
			stats.facePoolUsed = facePool->getCurrentlyUsed();
			stats.facePoolAvailable = facePool->getAvailableCount();

			// Overall statistics
			stats.totalAllocations = totalAllocations.Load();
			stats.totalDeallocations = totalDeallocations.Load();
			stats.totalMemoryUsed = totalMemoryUsed.Load();

			// Estimate memory usage
			// Assumption: Average cache has 500k voxels (halfway to 1M limit)
			// Each voxel is 16 bytes (12 for position + 4 for color)
			stats.estimatedCacheMemory = stats.cachePoolUsed * 500000 * sizeof(Voxel);

			// Assumption: Average face buffer has 50k faces
			// Each PackedFace is 8 bytes
			stats.estimatedFaceMemory = stats.facePoolUsed * 50000 * sizeof(PackedFace);

			return stats;
		}

		/**
		 * Log memory statistics
		 */
		void VoxelMemoryManager::logStats() const
		{
			auto stats = getStats();

			std::cout << "=== Memory Manager Stats ===" << std::endl;

			std::cout << "\nCache Pool:" << std::endl;
			std::cout << "  Total allocated: " << stats.cachePoolTotal << std::endl;
			std::cout << "  Currently used: " << stats.cachePoolUsed << std::endl;
			std::cout << "  Available: " << stats.cachePoolAvailable << std::endl;
			std::cout << "  Peak used: " << cachePool->getPeakUsed() << std::endl;

			std::cout << "\nFace Pool:" << std::endl;
			std::cout << "  Total allocated: " << stats.facePoolTotal << std::endl;
			std::cout << "  Currently used: " << stats.facePoolUsed << std::endl;
			std::cout << "  Available: " << stats.facePoolAvailable << std::endl;
			std::cout << "  Peak used: " << facePool->getPeakUsed() << std::endl;

			std::cout << "\nOverall:" << std::endl;
			std::cout << "  Total allocations: " << stats.totalAllocations << std::endl;
			std::cout << "  Total deallocations: " << stats.totalDeallocations << std::endl;
			std::cout << "  Currently active: " << (stats.totalAllocations - stats.totalDeallocations) << std::endl;

			std::cout << "\nEstimated Memory:" << std::endl;
			std::cout << "  Cache memory: " << (stats.estimatedCacheMemory / (1024 * 1024)) << " MB" << std::endl;
			std::cout << "  Face memory: " << (stats.estimatedFaceMemory / (1024 * 1024)) << " MB" << std::endl;
			std::cout << "  Total: " << ((stats.estimatedCacheMemory + stats.estimatedFaceMemory) / (1024 * 1024)) << " MB" << std::endl;

			std::cout << "============================" << std::endl;
		}

		/**
		 * Reset statistics counters
		 */
		void VoxelMemoryManager::resetStats()
		{
			totalAllocations.Store(0);
			totalDeallocations.Store(0);
			// Don't reset totalMemoryUsed - it tracks actual allocations
		}

		//=============================================================================
		// OBJECT POOL TEMPLATE IMPLEMENTATION
		//=============================================================================

		/**
		 * NOTE: Object pool is template-based, so implementation is in header
		 * 
		 * Key operations are all O(1):
		 * 
		 * ALLOCATE:
		 *   1. Lock mutex
		 *   2. If free list empty: expand pool (rare)
		 *   3. Pop from free list
		 *   4. Unlock mutex
		 *   5. Return pointer
		 * 
		 * DEALLOCATE:
		 *   1. Lock mutex
		 *   2. Reset object to default state
		 *   3. Push to free list
		 *   4. Unlock mutex
		 * 
		 * EXPAND POOL:
		 *   1. Allocate new block of N objects
		 *   2. Add all objects to free list
		 *   3. Store block in blocks vector
		 * 
		 * THREAD SAFETY:
		 *   - Mutex protects free list and blocks vector
		 *   - Lock held for minimal time (just list operations)
		 *   - No lock held during actual object use
		 */

		//=============================================================================
		// USAGE EXAMPLES
		//=============================================================================

		/**
		 * EXAMPLE 1: Basic Cache Allocation
		 * 
		 * // In CacheNode constructor
		 * VoxelMemoryManager* memMgr = getMemoryManager();
		 * 
		 * // Allocate cache
		 * std::vector<Voxel>* cache = memMgr->allocateCache();
		 * 
		 * // Use cache
		 * cache->push_back(Voxel(pos, color));
		 * 
		 * // Deallocate when done
		 * memMgr->deallocateCache(cache);
		 * 
		 * 
		 * EXAMPLE 2: RAII Wrapper (Recommended)
		 * 
		 * // Using PoolPtr for automatic cleanup
		 * VoxelCachePtr cache(
		 *     memMgr->allocateCache(),
		 *     memMgr,
		 *     &VoxelMemoryManager::deallocateCache
		 * );
		 * 
		 * // Use cache
		 * cache->push_back(Voxel(pos, color));
		 * 
		 * // Automatically deallocated when cache goes out of scope
		 * 
		 * 
		 * EXAMPLE 3: Pre-warming Before World Gen
		 * 
		 * // Estimate we'll need 1000 octree nodes
		 * size_t expectedNodes = 1000;
		 * 
		 * // Pre-warm pools
		 * memMgr->prewarmPools(expectedNodes, 10);
		 * 
		 * // Now generate world
		 * for (int i = 0; i < 1000000; ++i) {
		 *     storage->addVoxel(pos, color);
		 * }
		 * 
		 * // Allocations are now O(1) from pre-warmed pool
		 * 
		 * 
		 * EXAMPLE 4: Monitoring Memory Usage
		 * 
		 * // Get stats
		 * auto stats = memMgr->getStats();
		 * 
		 * // Check if we're running low on cache vectors
		 * if (stats.cachePoolAvailable < 10) {
		 *     std::cout << "WARNING: Cache pool nearly exhausted!" << std::endl;
		 * }
		 * 
		 * // Check memory usage
		 * size_t totalMemMB = (stats.estimatedCacheMemory + stats.estimatedFaceMemory) / (1024 * 1024);
		 * std::cout << "Using approximately " << totalMemMB << " MB" << std::endl;
		 */

		 //=============================================================================
		 // PERFORMANCE CHARACTERISTICS
		 //=============================================================================

		/**
		 * ALLOCATION PERFORMANCE:
		 * 
		 * WITHOUT POOL:
		 *   new std::vector<Voxel>()
		 *   - Time: ~100-500ns (depends on allocator)
		 *   - Fragmentation: High (scattered allocations)
		 *   - Thread contention: High (global allocator lock)
		 * 
		 * WITH POOL:
		 *   memMgr->allocateCache()
		 *   - Time: ~20-50ns (just pop from free list)
		 *   - Fragmentation: Low (pre-allocated blocks)
		 *   - Thread contention: Low (pool-specific lock)
		 * 
		 * SPEEDUP: 5-10x faster
		 * 
		 * 
		 * MEMORY OVERHEAD:
		 * 
		 * Per Pool:
		 *   - Free list: ~8 bytes per object in free list
		 *   - Block tracking: ~16 bytes per block
		 *   - Atomics/mutex: ~64 bytes
		 * 
		 * For 1000 objects:
		 *   - Without pool: 1000 * 16MB = 16GB (if all allocated)
		 *   - With pool: Same, but better locality and less fragmentation
		 * 
		 * Key benefit: Pre-allocation eliminates allocation cost during runtime
		 */

		//=============================================================================
		// TUNING GUIDE
		//=============================================================================

		/**
		 * POOL SIZE TUNING:
		 * 
		 * initialSize:
		 *   - Set to expected steady-state usage
		 *   - Too low: Expansion during runtime (slow)
		 *   - Too high: Wasted memory
		 *   - Recommended: 50-100 for cache pool
		 * 
		 * blockSize:
		 *   - Objects allocated per expansion
		 *   - Too low: Frequent expansions
		 *   - Too high: Memory waste
		 *   - Recommended: 50 for cache pool
		 * 
		 * maxBlocks:
		 *   - Maximum number of expansions
		 *   - Prevents runaway memory growth
		 *   - Recommended: 1000 (allows 50,000 objects with blockSize=50)
		 * 
		 * 
		 * EXAMPLE CONFIGURATIONS:
		 * 
		 * Small Scene (< 10M voxels):
		 *   cachePoolInitialSize = 20
		 *   cachePoolBlockSize = 10
		 *   cachePoolMaxBlocks = 100
		 * 
		 * Medium Scene (10-100M voxels):
		 *   cachePoolInitialSize = 100
		 *   cachePoolBlockSize = 50
		 *   cachePoolMaxBlocks = 500
		 * 
		 * Large Scene (> 100M voxels):
		 *   cachePoolInitialSize = 200
		 *   cachePoolBlockSize = 100
		 *   cachePoolMaxBlocks = 2000
		 */

		//=============================================================================
	    // DEBUGGING TIPS
	    //=============================================================================

		/**
		 * COMMON ISSUES:
		 * 
		 * 1. Pool Exhaustion
		 *    Symptom: allocateCache() returns nullptr
		 *    Cause: maxBlocks reached
		 *    Fix: Increase maxBlocks or check for leaks
		 * 
		 * 2. Memory Leak
		 *    Symptom: totalAllocations >> totalDeallocations
		 *    Cause: Missing deallocate calls
		 *    Fix: Use PoolPtr RAII wrapper
		 * 
		 * 3. Performance Degradation
		 *    Symptom: Allocations getting slower over time
		 *    Cause: Pool expansion during runtime
		 *    Fix: Prewarm pools before heavy operations
		 * 
		 * 4. Thread Contention
		 *    Symptom: High CPU usage in pool lock
		 *    Cause: Too many threads hitting pool simultaneously
		 *    Fix: Use thread-local pools or increase pool size
		 * 
		 * 
		 * DEBUGGING CHECKLIST:
		 * 
		 * [ ] Call logStats() periodically to monitor usage
		 * [ ] Check cachePoolAvailable > 0 before heavy operations
		 * [ ] Verify totalAllocations ~= totalDeallocations at shutdown
		 * [ ] Use PoolPtr to ensure automatic cleanup
		 * [ ] Prewarm pools before world generation
		 * [ ] Monitor peak usage to tune pool sizes
		 */

	} // namespace FastVoxel

} // namespace VoxelEngine