#pragma once
#include "EngineMath.h"
#include "VoxelMemoryManager.h"
#include "PackedFaceFormat.h"
#include "platform/Threading.h"
#include <memory>
#include <array>
#include <vector>
#include <unordered_map>
#include <glm/glm.hpp>

/**
 * FastVoxelStorage.h
 * 
 * OCTREE-BASED VOXEL STORAGE SYSTEM
 * 
 * Architecture:
 * - Pure voxel data (position + color) stored in octree nodes
 * - Each node holds minimum 1,000,000 voxels before splitting
 * - Splits into 8 children when limit reached
 * - "Cliff notes" (512-voxel summary) generated at split time for instant LOD
 * - Cache stored ONLY at leaf nodes, cliff notes at branch nodes
 * - No versioning, no change tracking - bebuild on modify
 * 
 * Pipeline Integration:
 * 1. World Gen: addVoxels() -> nodes auto-split at 1M
 * 2. Render: extractVisibleFaces() -> uses frustum + screen-space LOD
 * 3. LOD: Cliff notes vs. detailed decision based on screen projection
 */

namespace std
{
	template<>
	struct hash<glm::ivec3>
	{
		std::size_t operator()(const glm::ivec3& v) const noexcept
		{
			// FNV-1a hash for spatial hashing
			std::size_t hash = 2166136261u;
			hash = (hash ^ static_cast<std::size_t>(v.x)) * 16777619u;
			hash = (hash ^ static_cast<std::size_t>(v.y)) * 16777619u;
			hash = (hash ^ static_cast<std::size_t>(v.z)) * 16777619u;
			return hash;
		}
	};
}

namespace VoxelEngine
{

	namespace FastVoxel
	{

		using namespace Core;

		//=============================================================================
		// CACHE NODE - OCTREE STORAGE UNIT
		//=============================================================================

		/**
		 * Octree node storing voxels or child nodes
		 * 
		 * Storage Strategy:
		 * - LEAF NODE: Has cache vector with <= 1M voxels
		 * - BRANCH NODE: Has 8 children + cliff notes (512 voxels)
		 * - Cache cleared after split to save memory
		 * - Cliff notes provide instant low-res preview
		 * 
		 * Memory per node:
		 * - Leaf: ~16 MB (1M voxels)
		 * - Branch: ~8 KB (512 cliff note voxels)
		 */
		class CacheNode
		{
		public:
			// Node splits at 1 million voxels
			static constexpr size_t CACHE_LIMIT = 1000000;

			// Cliff notes: 512 representative voxels for LOD
			static constexpr size_t CLIFF_NOTES_SIZE = 512;

		private:
			// Spatial bounds of this node
			AABB bounds;

			// Voxel storage (leaf nodes only)
			// Uses pool allocation from VoxelMemoryManager
			std::vector<Voxel>* cache;

			// LOD representation (branch nodes only)
			// Generated when node splits, provides instant preview
			std::vector<Voxel>* cliffNotes;

			// Octree children (branch nodes only)
			std::array<std::unique_ptr<CacheNode>, 8> children;

			// Node state
			bool hasChildren;
			uint32_t voxelCount;

			// Memory manager for pool allocation
			VoxelMemoryManager* memManager;

		public:
			CacheNode(const AABB& nodeBounds, VoxelMemoryManager* manager);
			~CacheNode();

			//=========================================================================
			// VOXEL OPERATIONS
			//=========================================================================

			/**
			 * Add voxel to this node or appropriate child
			 * 
			 * Behavior:
			 * - If leaf: Add to cache, split if exceeds CACHE_LIMIT
			 * - If branch: Route to appropriate child octant
			 * 
			 * Called by: FastVoxelStorage::addVoxels()
			 */
			bool addVoxel(const Voxel& voxel);

			/**
			 * Add batch of voxels efficiently
			 * 
			 * Sorts voxels by octant for optimal insertion
			 * Called during world generation
			 */
			void addVoxels(const std::vector<Voxel>& voxels);

			/**
			 * Remove voxel at position (if exists)
			 * Returns true if voxel was found and removed
			 */
			bool removeVoxel(const glm::vec3& position);

			/**
			 * Get all voxels within region
			 * 
			 * Fast operation: "Looping through flat ~16 MB list is instant"
			 * Returns copy of voxels for thread safety
			 */
			std::vector<Voxel> getVoxelsInRegion(const AABB& region) const;

			//=========================================================================
			// FACE EXTRACTION (Core Pipeline Operation)
			//=========================================================================

			/**
			 * Extract visible faces for rendering
			 * 
			 * CRITICAL PATH - Most performance-sensitive operation
			 * 
			 * Algorithm:
			 * 1. Test frustum culling (OUTSIDE/INSIDE/INTERSECT)
			 * 2. Decide LOD: shouldUseCliffNotes() based on screen projection
			 * 3. If cliff notes: Extract from 512-voxel summary
			 * 4. If detailed: Extract from full cache using bury algorithm
			 * 5. Recurse to children if INTERSECT
			 * 
			 * @param batch Output face batch (modified in-place for efficiency)
			 * @param frustum View frustum for culling
			 * @param cameraPos Camera position for LOD calculation
			 * @param screenWidth Screen width in pixels
			 * @param screenHeight Screen height in pixels
			 * @param viewProj View-projection matrix for screen projection
			 * 
			 * Called by: FastVoxelStorage::extractVisibleFaces()
			 */
			void extractFaces(FaceBatch& batch,
							  const Frustum& frustum,
							  const glm::vec3& cameraPos,
							  int screenWidth,
							  int screenHeight,
							  const glm::mat4& viewProj) const;

			//=========================================================================
			// LOD DECISION (Screen-Space Based)
			//=========================================================================

			/**
			 * Decide if cliff notes should be used for this node
			 * 
			 * CORE REQUIREMENT: Screen-space LOD, not distance-based
			 * 
			 * Decision:
			 * - Project node bounds (8 corners) to screen space
			 * - Calculate screen-space width/height in pixels
			 * - If longestEdgeOnScreen > nodeResolution: Use detailed geometry
			 * - Else: Use cliff notes
			 * 
			 * This ensures far nodes use cliff notes, near nodes use full detail
			 * 
			 * @return true if cliff notes should be used (low detail)
			 */
			bool shouldUseCliffNotes(const glm::vec3& cameraPos,
									 int screenWidth,
									 int screenHeight,
									 const glm::mat4& viewProj) const;

			//=========================================================================
			// OCTREE OPERATIONS
			//=========================================================================

			/**
			 * Check if node needs splitting
			 * Called after voxel insertion
			 */
			bool needsSplit() const
			{
				return !hasChildren && cache && cache->size() > CACHE_LIMIT;
			}

			/**
			 * Split node into 8 children
			 * 
			 * CRITICAL OPERATION - Cliff notes generated here!
			 * 
			 * Steps:
			 * 1. Create 8 child nodes with octant bounds
			 * 2. Distribute voxels to children by position
			 * 3. GENERATE CLIFF NOTES (512-voxel summary)
			 * 4. Clear parent cache to save memory
			 * 5. Set hasChildren = true
			 * 
			 * After split:
			 * - Parent has cliff notes only
			 * - Children have detailed caches
			 * - Tree can handle billions of voxels via recursion
			 */
			void split();

			/**
			 * Generate cliff notes from children's data
			 * 
			 * Downsampling strategy:
			 * - Count total voxels in all children
			 * - Calculate skip factor: totalVoxels / CLIFF_NOTES_SIZE
			 * - Take every Nth voxel to create 512-voxel summary
			 * 
			 * Called by: split()
			 */
			void generateCliffNotes();

			//=========================================================================
			// QUERIES
			//=========================================================================

			bool isLeaf() const { return !hasChildren; }
			bool hasCliffNotes() const { return cliffNotes != nullptr; }
			uint32_t getVoxelCount() const { return voxelCount; }
			const AABB& getBounds() const { return bounds; }
			const std::array<std::unique_ptr<CacheNode>, 8>& getChildren() const { return children; }

			/**
			 * Calculate which octant (0-7) a position belongs to
			 * Used during voxel insertion and octree traversal
			 */
			int getOctant(const glm::vec3& pos) const;

			/**
			 * Get bounds of child octant
			 */
			AABB getChildBounds(int octant) const;

		private:
			/**
			 * Bury algorithm: Extract only exposed faces
			 * 
			 * For each voxel, check 6 neighbors:
			 * - If neighbor exists: Face is buried (skip)
			 * - If no neighbor: Face is exposed (add to batch)
			 * 
			 * Uses spatial hash for O(1) neighbor lookups
			 */
			void buryAndExtractFaces(const std::vector<Voxel>& voxels, FaceBatch& batch) const;

			/**
			 * Calculate 2D slice coordinates for a face
			 *
			 * PURPOSE: Map 3D voxel position to 2D coordinates within an axis-aligned slice
			 *
			 * ALGORITHM:
			 * - band = position along face normal axis
			 * - posX, posY = position within slice plane
			 */
			void calculateSliceCoordinates(const glm::ivec3& gridPos,
										   int axis,
										   uint8_t& band,
										   uint8_t& posX,
										   uint8_t& posY) const;

			/**
			 * Build spatial hash for fast neighbor queries
			 * Key: grid position, Value: voxel exists
			 */
			std::unordered_map<glm::ivec3, bool> buildSpatialHash(const std::vector<Voxel>& voxels) const;
		};

		//=============================================================================
		// FAST VOXEL STORAGE - OCTREE ROOT + MANAGEMENT
		//=============================================================================

		/**
		 * Top-level voxel storage system
		 * 
		 * Responsibilities:
		 * - Manage octree root node
		 * - Coordinate memory allocation
		 * - Provide high-level voxel operations
		 * - Extract faces for rendering
		 * 
		 * Does NOT handle:
		 * - Rendering (that's FastVoxelRenderer)
		 * - Mesh generation (that's FastMeshGenerator)
		 * - LOD management (that's per-node decision)
		 */
		class FastVoxelStorage
		{
		public:
			struct Config
			{
				float worldSize = 10000.0f;  // World bounds: [-5000, 5000]
				bool enableStats = true;

				// Memory pool configuration
				VoxelMemoryManager::PoolConfig memoryConfig;
			};

			struct Stats
			{
				Atomic<uint64_t> totalVoxels{ 0 };
				Atomic<uint32_t> totalNodes{ 0 };
				Atomic<uint32_t> leafNodes{ 0 };
				Atomic<uint32_t> branchNodes{ 0 };

				uint32_t maxDepth = 0;
				size_t memoryUsed = 0;
			};

		private:
			Config config;
			Stats stats;

			// Octree root
			std::unique_ptr<CacheNode> root;

			// Memory management
			std::unique_ptr<VoxelMemoryManager> memManager;

			// World bounds
			AABB worldBounds;

			// Thread safety for modifications
			mutable Mutex storageMutex;

			// Batch operation mode (defer stats updates)
			bool deferStatsUpdates = false;

		public:
			FastVoxelStorage(const Config& cfg = Config());
			~FastVoxelStorage();

			//=========================================================================
			// VOXEL OPERATIONS
			//=========================================================================
			
			/**
			 * Add single voxel
			 * Wraps addVoxels() for convenience
			 */
			void addVoxel(const glm::vec3& position, uint32_t color);

			/**
			 * Add batch of voxels efficiently
			 * 
			 * Batch mode:
			 * - Call beginBatch() first
			 * - Add voxels in groups of ~10,000
			 * - Call endBatch() to update stats
			 * 
			 * This avoids repeated stats updates during world gen
			 */
			void addVoxels(const std::vector<std::pair<glm::vec3, uint32_t>>& voxels);

			/**
			 * Remove voxel at position
			 */
			bool removeVoxel(const glm::vec3& position);

			/**
			 * Clear all voxels (reset octree)
			 */
			void clear();

			//=========================================================================
			// FACE EXTRACTION (Primary Render Path)
			//=========================================================================

			/**
			 * Extract visible faces for rendering
			 * 
			 * PRIMARY RENDER PATH - Called every frame
			 * 
			 * Integration with renderer:
			 * 1. RenderPipeline calls this with camera frustum
			 * 2. Returns sorted FaceBatch ready for greedy meshing
			 * 3. FastMeshGenerator converts faces -> mesh
			 * 4. FastVoxelRenderer uploads mesh -> GPU
			 * 
			 * Performance:
			 * - Frustum culling reduces nodes visited
			 * - Screen-space LOD uses cliff notes for distant nodes
			 * - Spatial hash makes bury algorithm O(n)
			 * - Typical: few million faces -> ~1ms sort -> ~1-2ms greedy mesh
			 * 
			 * @param frustum View frustum for culling
			 * @param cameraPos Camera position for LOD
			 * @param screenWidth Screen width for projection calculation
			 * @param screenHeight Screen height for projection calculation
			 * @param viewProj View-projection matrix for screen projection
			 * @return Sorted FaceBatch ready for greedy meshing
			 */
			FaceBatch extractVisibleFaces(const Frustum& frustum,
										  const glm::vec3& cameraPos,
										  int screenWidth,
										  int screenHeight,
										  const glm::mat4& viewProj) const;

			/**
			 * Extract faces in specific bounds (for predictive loading)
			 * 
			 * Used by: RenderPipeline for async mesh generation
			 * Loads geometry around predicted camera positions
			 */
			FaceBatch extractFacesInBounds(const AABB& bounds,
										   const glm::vec3& cameraPos,
										   int screenWidth,
										   int screenHeight,
										   const glm::mat4& viewProj) const;

			//=========================================================================
			// BATCH OPERATIONS (World Generation)
			//=========================================================================

			/**
			 * Begin batch mode - defer stats updates
			 * Use during world generation for performance
			 */
			void beginBatch();

			/**
			 * End batch mode - update all stats
			 */
			void endBatch();

			//=========================================================================
			// QUERIES
			//=========================================================================

			const Stats& getStats() const { return stats; }
			const Config& getConfig() const { return config; }
			VoxelMemoryManager* getMemoryManager() { return memManager.get(); }
			const AABB& getWorldBounds() const { return worldBounds; }

			/**
			 * Get voxels in region (for editing/inspection)
			 */
			std::vector<Voxel> getVoxelsInRegion(const AABB& region) const;

			/**
			 * Raycast through voxel world
			 * Returns true if hit, fills hitPos, hitNormal, hitColor
			 */
			bool raycast(const Ray& ray,
						 float maxDistance,
						 glm::vec3& hitPos,
						 glm::vec3& hitNormal,
						 uint32_t& hitColor) const;

		private:
			/**
			 * Update tree statistics recursively
			 * Called after batch operations
			 */
			void updateTreeStats();

			/**
			 * Recursive stats traversal
			 */
			void updateNodeStats(CacheNode* node, uint32_t depth);
		};

	} // namespace FastVoxel

} // namespace VoxelEngine