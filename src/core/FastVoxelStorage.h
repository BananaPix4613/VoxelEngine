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

namespace std
{
	template<>
	struct hash<glm::ivec3>
	{
		std::size_t operator()(const glm::ivec3& v) const noexcept
		{
			// FNV-1a hash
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

		// Voxel Data Structure
		struct Voxel
		{
			glm::vec3 position;  // World position (12 bytes)
			uint32_t color;      // ARGB color (4 bytes)

			Voxel() : position(0.0f), color(0xFFFFFFFF) {}
			Voxel(const glm::vec3& pos, uint32_t col) : position(pos), color(col) {}

			// For fast sorting and spatial queries
			bool operator<(const Voxel& other) const
			{
				// Z-X-Y ordering for cache locality
				if (position.z != other.position.z) return position.z < other.position.z;
				if (position.x != other.position.x) return position.x < other.position.x;
				return position.y < other.position.y;
			}
		};

		// Cache Node - Core storage unit for voxels
		class CacheNode
		{
		public:
			static constexpr size_t CACHE_LIMIT = 1000000;  // 1M voxels per node
			static constexpr size_t CLIFF_NOTES_SIZE = 512; // Downsampled LOD data

		private:
			// Spatial bounds
			AABB bounds;

			// Voxel storage - using pointer for pool allocation
			std::vector<Voxel>* cache;

			// LOD representation (cliff notes)
			std::vector<Voxel>* cliffNotes;

			// Octree children
			std::array<std::unique_ptr<CacheNode>, 8> children;

			// Node metadata
			bool hasChildren;
			uint32_t voxelCount;
			uint32_t version;  // For change tracking

			// Memory manager reference
			VoxelMemoryManager* memManager;

			// Thread safety
			mutable ReadWriteLock rwLock;

		public:
			CacheNode(const AABB& nodeBounds, VoxelMemoryManager* manager);
			~CacheNode();

			// Voxel Operations
			// Add single voxel
			bool addVoxel(const Voxel& voxel);

			// Add batch of voxels
			void addVoxels(const std::vector<Voxel>& voxels);

			// Remove voxel at position (returns true if found)
			bool removeVoxel(const glm::vec3& position);

			// Query voxel at position
			const Voxel* getVoxel(const glm::vec3& position) const;

			// Get all voxels in region
			std::vector<Voxel> getVoxelsInRegion(const AABB& region) const;

			// Node Management
			// Split node when cache exceeds limit
			void split();

			// Merge children if total voxels below threshold
			void tryMerge();

			// Generate cliff notes (LOD data)
			void generateCliffNotes();

			// Clear all voxels
			void clear();

			// Create packed face from voxel
			PackedFace createPackedFace(const Voxel& voxel, FaceAxis axis) const;

			// Face Extraction
			// Extract visible faces from this node
			void extractFaces(FaceBatch& batch, int lodLevel = 0) const;

			// Extract faces with culling against frustum
			void extractFacesCulled(FaceBatch& batch, const Frustum& frustum, int lodLevel = 0) const;

			// Queries
			bool isLeaf() const { return !hasChildren; }
			bool isEmpty() const { return voxelCount == 0; }
			bool needsSplit() const { return cache && cache->size() > CACHE_LIMIT; }

			const std::array<std::unique_ptr<CacheNode>, 8>& getChildren() const { return children; }
			const AABB& getBounds() const { return bounds; }			
			uint32_t getVoxelCount() const { return voxelCount; }
			uint32_t getVersion() const { return version; }

			// Helper to determine which octant a position belongs to
			int getOctant(const glm::vec3& pos) const;

			// Get memory usage in bytes
			size_t getMemoryUsage() const;

			// LOD Support
			const std::vector<Voxel>* getCliffNotes() const { return cliffNotes; }
			bool hasCliffNotes() const { return cliffNotes != nullptr; }

			// Determine if should use cliff notes based on screen projection
			bool shouldUseCliffNotes(const glm::mat4& mvp, float screenHeight) const;

		private:
			// Recursive face extraction
			void extractFacesRecursive(FaceBatch& batch, int lodLevel) const;

			// "Bury algorithm" - check if voxel face is exposed
			bool isFaceExposed(const Voxel& voxel, FaceAxis axis) const;

			// Thread-safe cache access
			std::vector<Voxel>* getOrCreateCache();
		};

		// Fast Voxel Storage System
		class FastVoxelStorage
		{
		public:
			// Configuration
			struct Config
			{
				float worldSize = 10000.0f;
				bool autoSplit = true;
				bool autoMerge = true;
				float mergeFactor = 0.25f; // Merge if children have < 25% of CACHE_LIMIT total
				bool generateCliffNotes = true;
				size_t cliffNotesInterval = 100; // Generate cliff notes every N splits
			} config;

		private:
			// Root of the cache tree
			std::unique_ptr<CacheNode> root;

			// Memory manager
			std::unique_ptr<VoxelMemoryManager> memoryManager;

			// World bounds
			AABB worldBounds;

			// Statistics
			struct Statistics
			{
				Atomic<size_t> totalVoxels{ 0 };
				Atomic<size_t> totalNodes{ 0 };
				Atomic<size_t> leafNodes{ 0 };
				Atomic<size_t> facesExtracted{ 0 };
				Atomic<size_t> memoryUsed{ 0 };
				Atomic<double> lastSplitTime{ 0 };
				Atomic<double> lastMergeTime{ 0 };
				Atomic<double> lastFaceExtractionTime{ 0 };
			} mutable stats;

			// Thread pool for parallel operations
			ThreadPool* workerPool;

			// Dirty tracking for incremental updates
			std::vector<CacheNode*> dirtyNodes;
			Mutex dirtyMutex;

			bool deferStatsUpdates = false;

		public:
			FastVoxelStorage(const Config& cfg = Config());
			~FastVoxelStorage();

			// Voxel Operations
			// Add voxel at world position
			void addVoxel(const glm::vec3& position, uint32_t color);

			// Add batch of voxels (more efficient)
			void addVoxels(const std::vector<std::pair<glm::vec3, uint32_t>>& voxels);

			// Remove voxel at position
			bool removeVoxel(const glm::vec3& position);

			// Query voxel at position
			const Voxel* getVoxel(const glm::vec3& position) const;

			// Modify voxel color
			bool setVoxelColor(const glm::vec3& position, uint32_t color);

			// Region Operations
			// Fill region with voxels
			void fillRegion(const AABB& region, uint32_t color);

			// Clear region
			void clearRegion(const AABB& region);

			// Get all voxels in region
			std::vector<Voxel> queryRegion(const AABB& region) const;

			// Face Extraction
			// Extract all visible faces for rendering
			FaceBatch extractAllFaces() const;

			// Extract faces visible with frustum (thread-safe)
			FaceBatch extractVisibleFaces(const Frustum& frustum) const;

			// Extract faces in expanded area (for predictive loading)
			FaceBatch extractVisibleFaces(const Frustum& frustum, const glm::vec3& center, float radius) const;

			// Extract faces with LOD based on camera
			FaceBatch extractFacesLOD(const glm::vec3& cameraPos, const Frustum& frustum) const;

			// Extract faces within a bounding box (thread-safe)
			FaceBatch extractFacesInBounds(const AABB& bounds) const;

			// Optimization
			// Optimize tree structure (split/merge as needed)
			void optimizeTree();

			// Force regeneration of all cliff notes
			void regenerateAllCliffNotes();

			// Get all leaf nodes in tree
			void collectLeafNodes(std::vector<const CacheNode*>& leafNodes) const;

			// Defragment memory pools
			void defragmentMemory();

			// Ray Casting
			// Cast ray through voxel world
			bool raycast(const Ray& ray, float maxDistance,
						 glm::vec3& hitPos, glm::vec3& hitNormal, uint32_t& hitColor) const;

			// Get all voxels along ray
			std::vector<Voxel> rayMarch(const Ray& ray, float maxDistance, float stepSize = 1.0f) const;

			// Serialization
			bool saveToFile(const std::string& filename) const;
			bool loadFromFile(const std::string& filename);

			// Statistics
			struct StorageStats
			{
				size_t totalVoxels = 0;
				size_t totalNodes = 0;
				size_t leafNodes = 0;
				size_t memoryUsed = 0;
				size_t cacheUtilization = 0;    // Average % of CACHE_LIMIT used
				float averageNodeDepth = 0.0f;
				float compressionRatio = 0.0f;  // With cliff notes
			};

			StorageStats getStats() const;
			void logStats() const;

			// Configuration
			const Config& getConfig() const { return config; }
			void updateConfig(const Config& newConfig);

			// Memory Management
			VoxelMemoryManager* getMemoryManager() { return memoryManager.get(); }
			const VoxelMemoryManager* getMemoryManager() const { return memoryManager.get(); }

			// Deferred stat updates
			void beginBatchOperation() { deferStatsUpdates = true; }
			void endBatchOperation()
			{
				deferStatsUpdates = false;
				updateTreeStats();
			}

			// Clear all voxels
			void clear();

			// Debug Helpers
			// Visualize tree structure
			void debugPrintTree() const;
			
			// Get tree depth
			int getTreeDepth() const;

			// Validate tree integrity
			bool validateTree() const;

			// Verify tree state
			void verifyTreeState() const;

		private:
			// Recursive helpers
			CacheNode* findNodeForPosition(const glm::vec3& position);
			const CacheNode* findNodeForPosition(const glm::vec3& position) const;

			// Parallel face extraction
			void extractFacesParallel(CacheNode* node, FaceBatch& batch, int lodLevel) const;

			// Mark node as dirty for incremental updates
			void markDirty(CacheNode* node);
			void updateTreeStats();

			// Node counting
			size_t countAllNodes() const;
			size_t countLeafNodes() const;

			// Process dirty nodes
			void processDirtyNodes();

			// Tree traversal helpers
			void traverseDepthFirst(const std::function<void(CacheNode*)>& visitor);
			void traverseBreadthFirst(const std::function<void(CacheNode*)>& visitor);

			// Optimize individual node
			void optimizeNode(CacheNode* node);
		};

		// Utility Functions
		// Convert world position to band coordinates for face packing
		inline uint8_t worldToBand(float worldCoord, float bandSize = 1.0f)
		{
			return static_cast<uint8_t>(std::clamp(worldCoord / bandSize, 0.0f, 255.0f));
		}

		// Convert band back to world coordinate
		inline float bandToWorld(uint8_t band, float bandSize = 1.0f)
		{
			return band * bandSize;
		}

	} // namespace FastVoxel

} // namespace VoxelEngine