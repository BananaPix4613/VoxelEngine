#include "FastVoxelStorage.h"
#include "platform/FileSystem.h"
#include <algorithm>
#include <chrono>
#include <iostream>
#include <queue>
#include <stack>
#include <unordered_set>

/**
 * FastVoxelStorage.cpp - Complete Implementation Pseudocode
 * 
 * ARCHITECTURE OVERVIEW:
 * - Octree with 1M voxel limit per node
 * - Cliff notes (512 voxels) generated at split time
 * - Screen-space LOD decisions
 * - Spatial hash for O(1) neighbor lookups
 * 
 * PERFORMANCE TARGETS:
 * - Face extraction: ~1ms for visible set
 * - Node split: < 10ms
 * - Cliff notes generation: < 5ms
 */

namespace VoxelEngine
{

	namespace FastVoxel
	{

		//=============================================================================
		// CACHE NODE IMPLEMENTATION
		//=============================================================================

		/**
		 * Constructor
		 * Creates empty leaf node with given bounds
		 */
		CacheNode::CacheNode(const AABB& nodeBounds, VoxelMemoryManager* manager)
		{
			this->bounds = bounds;
			this->memManager = manager;
			this->hasChildren = false;
			this->voxelCount = 0;

			// Allocate cache from pool
			if (memManager)
			{
				cache = memManager->allocateCache();
			}
			else
			{
				cache = new std::vector<Voxel>();
			}

			// Reserve reasonable initial capacity
			cache->reserve(1024);

			// Cliff notes only created when splitting
			cliffNotes = nullptr;
		}

		/**
		 * Destructor
		 * Clean up resources recursively
		 */
		CacheNode::~CacheNode()
		{
			// Deallocate cache
			if (cache)
			{
				if (memManager)
				{
					memManager->deallocateCache(cache);
				}
				else
				{
					delete cache;
				}
				cache = nullptr;
			}

			// Deallocate cliff notes
			if (cliffNotes)
			{
				if (memManager)
				{
					memManager->deallocateCache(cliffNotes);
				}
				else
				{
					delete cliffNotes;
				}
				cliffNotes = nullptr;
			}

			// Children are unique_ptr, automatically cleaned up
		}

		//-----------------------------------------------------------------------------
		// VOXEL OPERATIONS
		//-----------------------------------------------------------------------------

		/**
		 * Add single voxel to appropriate location
		 * 
		 * ALGORITHM:
		 * 1. If leaf: Add to cache, check if split needed
		 * 2. If branch: Route to appropriate child octant
		 * 
		 * PERFORMANCE: O(log n) - depth of tree
		 */
		bool CacheNode::addVoxel(const Voxel& voxel)
		{
			// Bounds check - critical for correctness
			if (!bounds.contains(voxel.position))
			{
				std::cerr << "ERROR: Voxel outside node bounds!" << std::endl;
				return false;
			}

			// Update voxel count
			voxelCount++;

			if (hasChildren)
			{
				// BRANCH NODE: Route to children
				int octant = getOctant(voxel.position);

				if (octant >= 0 && octant < 8 && children[octant])
				{
					children[octant]->addVoxel(voxel);
				}
				else
				{
					std::cerr << "ERROR: Invalid octant or null child!" << std::endl;
				}
			}
			else
			{
				// LEAF NODE: Add to cache
				if (!cache)
				{
					std::cerr << "ERROR: Null cache in leaf node!" << std::endl;
					return false;
				}

				cache->push_back(voxel);

				// Check if we need to split
				if (cache->size() > CACHE_LIMIT)
				{
					split();
				}
			}
		}

		/**
		 * Add batch of voxels efficiently
		 * 
		 * OPTIMIZATION: Sort by octant before insertion to minimize cache misses
		 */
		void CacheNode::addVoxels(const std::vector<Voxel>& voxels)
		{
			if (voxels.empty()) return;

			if (hasChildren)
			{
				// BRANCH NODE: Sort by octant, then batch insert

				// Bucket voxels by octant (0-7)
				std::vector<Voxel> octantBuckets[8];

				for (const auto& voxel : voxels)
				{
					if (!bounds.contains(voxel.position)) continue;

					int octant = getOctant(voxel.position);
					if (octant >= 0 && octant < 8)
					{
						octantBuckets[octant].push_back(voxel);
					}
				}

				// Insert each bucket into appropriate child
				for (int i = 0; i < 8; ++i)
				{
					if (!octantBuckets[i].empty() && children[i])
					{
						children[i]->addVoxels(octantBuckets[i]);
					}
				}

				// Update count
				voxelCount += voxels.size();
			}
			else
			{
				// LEAF NODE: Add all to cache

				if (!cache)
				{
					std::cerr << "ERROR: Null cache in leaf node!" << std::endl;
					return;
				}

				// Reserve space to avoid reallocations
				cache->reserve(cache->size() + voxels.size());

				for (const auto& voxel : voxels)
				{
					if (bounds.contains(voxel.position))
					{
						cache->push_back(voxel);
					}
				}

				voxelCount += voxels.size();

				// Check if split needed after batch
				if (cache->size() > CACHE_LIMIT)
				{
					split();
				}
			}
		}

		/**
		 * Remove voxel at exact position
		 * 
		 * PERFORMANCE: O(n) in leaf node - linear search
		 * Consider spatial hash if removal is frequent
		 */
		bool CacheNode::removeVoxel(const glm::vec3& position)
		{
			if (!bounds.contains(position))
			{
				return false;
			}

			if (hasChildren)
			{
				// BRANCH NODE: Route to child
				int octant = getOctant(position);

				if (octant >= 0 && octant < 8 && children[octant])
				{
					bool removed = children[octant]->removeVoxel(position);
					if (removed)
					{
						voxelCount--;
					}
					return removed;
				}
				return false;
			}
			else
			{
				// LEAF NODE: Search cache

				if (!cache) return false;

				// Linear search with floating point tolerance
				const float EPSILON = 0.001f;

				for (auto it = cache->begin(); it != cache->end(); ++it)
				{
					if (glm::length(it->position - position) < EPSILON)
					{
						cache->erase(it);
						voxelCount--;
						return true;
					}
				}

				return false;
			}
		}

		/**
		 * Get all voxels within region
		 * 
		 * OPTIMIZATION: "Looping through flat ~16MB list is instant"
		 * This is a key design insight - don't over-optimize with fancy structures
		 */
		std::vector<Voxel> CacheNode::getVoxelsInRegion(const AABB& region) const
		{
			std::vector<Voxel> result;

			// Early out if no intersection
			if (!bounds.intersects(region))
			{
				return result;
			}

			if (hasChildren)
			{
				// BRANCH NODE: Recurse to children
				for (const auto& child : children)
				{
					if (child)
					{
						auto childVoxels = child->getVoxelsInRegion(region);
						result.insert(result.end(), childVoxels.begin(), childVoxels.end());
					}
				}
			}
			else
			{
				// LEAF NODE: Filter cache

				if (!cache) return result;

				// Reserve approximate size to reduce reallocations
				result.reserve(cache->size() / 8);

				for (const auto& voxel : *cache)
				{
					if (region.contains(voxel.position))
					{
						result.push_back(voxel);
					}
				}
			}

			return result;
		}

		//-----------------------------------------------------------------------------
		// FACE EXTRACTION (CRITICAL PATH)
		//-----------------------------------------------------------------------------

		/**
		 * Extract visible faces for rendering
		 * 
		 * CRITICAL OPERATION - Most performance-sensitive part of engine
		 * 
		 * ALGORITHM:
		 * 1. Frustum cull (OUTSIDE/INSIDE/INTERSECT)
		 * 2. Screen-space LOD decision (cliff notes vs. detailed)
		 * 3. Bury algorithm (extract only exposed faces)
		 * 4. Recurse or extract based on decision
		 * 
		 * PERFORMANCE TARGET: ~1ms for typical visible set
		 */
		void CacheNode::extractFaces(FaceBatch& batch,
									 const Frustum& frustum,
									 const glm::vec3& cameraPos,
									 int screenWidth,
									 int screenHeight,
									 const glm::mat4& viewProj) const
		{
			// STEP 1: Frustum Culling
			auto cullResult = frustum.containsAABB(bounds);

			if (cullResult == Frustum::OUTSIDE)
			{
				// Completely outside - skip this node and all children
				return;
			}

			// STEP 2: LOD Decision (screen-space based)
			bool useCliffNotes = shouldUseCliffNotes(cameraPos, screenWidth,
													 screenHeight, viewProj);

			if (cullResult == Frustum::INSIDE)
			{
				// Completely inside frustum - extract all without per-face tests

				if (useCliffNotes && cliffNotes)
				{
					// Use low-detail representation
					buryAndExtractFaces(*cliffNotes, batch);
				}
				else if (cache)
				{
					// Use high-detail representation
					buryAndExtractFaces(*cache, batch);
				}
				else if (hasChildren)
				{
					// No cache, but have children - recurse
					// This handles the case where we want detail but parent cache is cleared
					for (const auto& child : children)
					{
						if (child)
						{
							child->extractFaces(batch, frustum, cameraPos,
												screenWidth, screenHeight, viewProj);
						}
					}
				}
				return;
			}

			// STEP 3: Partial intersection - need more careful handling
			if (hasChildren)
			{
				if (useCliffNotes && cliffNotes)
				{
					// Far away - use cliff notes for this level
					buryAndExtractFaces(*cliffNotes, batch);
				}
				else
				{
					// Close enough - recurse to children for more detail
					for (const auto& child : children)
					{
						if (child)
						{
							child->extractFaces(batch, frustum, cameraPos,
												screenWidth, screenHeight, viewProj);
						}
					}
				}
			}
			else if (cache)
			{
				// Leaf node - extract from cache
				// Note: bury algorithm handles per-voxel processing
				buryAndExtractFaces(*cache, batch);
			}
		}

		/**
		 * Screen-space LOD decision
		 * 
		 * CORE ALGORITHM: "Split if longest edge projected on screen > region resolution"
		 * 
		 * REASONING:
		 * - Far nodes: Few pixels on screen -> cliff notes sufficient
		 * - Near nodes: Many pixels on screen -> need full detail
		 * - Screen space accounts for both distance AND zoom level
		 */
		bool CacheNode::shouldUseCliffNotes(const glm::vec3& cameraPos,
											int screenWidth,
											int screenHeight,
											const glm::mat4& viewProj) const
		{
			// Can't use cliff notes if we don't have them
			if (!cliffNotes) return false;

			// Leaf nodes always use their cache
			if (isLeaf()) return false;

			// STEP 1: Project all 8 corners of node bounds to screen space
			glm::vec3 corners[8];
			corners[0] = glm::vec3(bounds.min.x, bounds.min.y, bounds.min.z);
			corners[1] = glm::vec3(bounds.max.x, bounds.min.y, bounds.min.z);
			corners[2] = glm::vec3(bounds.max.x, bounds.max.y, bounds.min.z);
			corners[3] = glm::vec3(bounds.min.x, bounds.max.y, bounds.min.z);
			corners[4] = glm::vec3(bounds.min.x, bounds.min.y, bounds.max.z);
			corners[5] = glm::vec3(bounds.max.x, bounds.min.y, bounds.max.z);
			corners[6] = glm::vec3(bounds.max.x, bounds.max.y, bounds.max.z);
			corners[7] = glm::vec3(bounds.min.x, bounds.max.y, bounds.max.z);

			float minX = FLT_MAX, maxX = -FLT_MAX;
			float minY = FLT_MAX, maxY = -FLT_MAX;
			bool anyVisible = false;

			for (const auto& corner : corners)
			{
				// Transform to clip space
				glm::vec4 clip = viewProj * glm::vec4(corner, 1.0f);

				// Only consider points in front of camera
				if (clip.w > 0.0f)
				{
					anyVisible = true;

					// Perspective divide to NDC space [-1, 1]
					glm::vec3 ndc = glm::vec3(clip) / clip.w;

					// Track min/max to get bounding rectangle
					minX = std::min(minX, ndc.x);
					maxX = std::max(maxX, ndc.x);
					minY = std::min(minY, ndc.y);
					maxY = std::max(maxY, ndc.y);
				}
			}

			// If completely behind camera, use cliff notes
			if (!anyVisible)
			{
				return true;
			}

			// STEP 2: Convert NDC bounds to pixel dimensions
			// NDC space is [-1, 1], screen space is [0, width/height]
			float screenWidthPixels = (maxX - minX) * 0.5f * screenWidth;
			float screenHeightPixels = (maxY - minY) * 0.5f * screenHeight;
			float maxExtentPixels = std::max(screenWidthPixels, screenHeightPixels);

			// STEP 3: Get longest edge of node in world space
			glm::vec3 size = bounds.max - bounds.min;
			float longestEdge = std::max(size.x, std::max(size.y, size.z));

			// STEP 4: Make LOD decision
			// If screen projection is smaller than actual size, use low detail
			//
			// EXAMPLE:
			// - Node is 100 units wide
			// - Projects to 50 pixels on screen
			// - 50 < 100, so use cliff notes (far away, don't need detail)
			//
			// - Same node closer
			// - Projects to 500 pixels on screen
			// - 500 > 100, so use full detail (close, need pixel accuracy)

			return maxExtentPixels < longestEdge;
		}

		/**
		 * Bury algorithm with spatial hash
		 * 
		 * ALGORITHM:
		 * 1. Build spatial hash map (position -> exists)
		 * 2. For each voxel, check 6 neighbors
		 * 3. If no neighbor in direction, face is exposed
		 * 4. Pack exposed face into batch
		 * 
		 * PERFORMANCE: O(n) with spatial hash, O(n^2) without
		 * The spatial hash is CRITICAL for performance
		 */
		void CacheNode::buryAndExtractFaces(const std::vector<Voxel>& voxels,
											FaceBatch& batch) const
		{
			if (voxels.empty()) return;

			// STEP 1: Build spatial hash for O(1) neighbor lookups
			// Key insight: "Looping through flat list is instant"

			std::unordered_map<glm::ivec3, uint32_t> voxelMap;
			voxelMap.reserve(voxels.size());

			for (const auto& v : voxels)
			{
				// Snap to integer grid position
				glm::ivec3 gridPos(
					static_cast<int>(std::floor(v.position.x)),
					static_cast<int>(std::floor(v.position.y)),
					static_cast<int>(std::floor(v.position.z))
				);

				// Store color for this position
				voxelMap[gridPos] = true;
			}

			// STEP 2: Check each voxel's 6 neighbors
			const glm::ivec3 neighborOffsets[6] = {
				glm::ivec3(1, 0, 0),   // +X (axis 0)
				glm::ivec3(-1, 0, 0),  // -X (axis 1)
				glm::ivec3(0, 1, 0),   // +Y (axis 2)
				glm::ivec3(0, -1, 0),  // -Y (axis 3)
				glm::ivec3(0, 0, 1),   // +Z (axis 4)
				glm::ivec3(0, 0, -1)   // -Z (axis 5)
			};

			for (const auto& voxel : voxels)
			{
				glm::ivec3 gridPos(
					static_cast<int>(std::floor(voxel.position.x)),
					static_cast<int>(std::floor(voxel.position.y)),
					static_cast<int>(std::floor(voxel.position.z))
				);

				// Check each of 6 face directions
				for (int axis = 0; axis < 6; ++axis)
				{
					glm::ivec3 neighborPos = gridPos + neighborOffsets[axis];

					// If no neighbor exists, face is exposed
					if (voxelMap.find(neighborPos) == voxelMap.end())
					{
						// STEP 3: Create PackedFace
						// Need to project voxel position onto axis-aligned slice

						uint8_t axisDir = static_cast<uint8_t>(axis);
						uint8_t band, posX, posY;

						// Calculate slice coordinates based on face direction
						// This maps 3D position into 2D slice coordinates
						calculateSliceCoordinates(gridPos, axis, band, posX, posY);

						PackedFace face(axisDir, band, posY, posX, voxel.color);
						batch.addFace(face);
					}
				}
			}
		}

		/**
		 * Calculate 2D slice coordinates for a face
		 * 
		 * PURPOSE: Map 3D voxel position to 2D coordinates within an axis-aligned slice
		 * 
		 * ALGORITHM:
		 * - band = position along face normal axis
		 * - posX, posY = position within slice plane
		 */
		void CacheNode::calculateSliceCoordinates(const glm::ivec3& gridPos,
												  int axis,
												  uint8_t& band,
												  uint8_t& posX,
												  uint8_t& posY) const
		{
			// Map world coordinates to slice coordinates based on axis
			// Each axis has its own coordinate mapping

			switch (axis)
			{
				case 0: // +X face
				case 1: // -X face
					band = static_cast<uint8_t>(gridPos.x & 0xFF);
					posX = static_cast<uint8_t>(gridPos.z & 0xFF);
					posY = static_cast<uint8_t>(gridPos.y & 0xFF);
					break;

				case 2: // +Y face
				case 3: // -Y face
					band = static_cast<uint8_t>(gridPos.y & 0xFF);
					posX = static_cast<uint8_t>(gridPos.x & 0xFF);
					posY = static_cast<uint8_t>(gridPos.z & 0xFF);
					break;

				case 4: // +Z face
				case 5: // -Z face
					band = static_cast<uint8_t>(gridPos.z & 0xFF);
					posX = static_cast<uint8_t>(gridPos.x & 0xFF);
					posY = static_cast<uint8_t>(gridPos.y & 0xFF);
					break;

				default:
					band = posX = posY = 0;
					break;
			}
		}

		//-----------------------------------------------------------------------------
		// OCTREE OPERATIONS
		//-----------------------------------------------------------------------------

		/**
		 * Split node into 8 children
		 * 
		 * CRITICAL OPERATION - This is where cliff notes are generated!
		 * 
		 * ALGORITHM:
		 * 1. Create 8 child nodes with octant bounds
		 * 2. Distribute voxels to children by position
		 * 3. Generate cliff notes (512-voxel summary)
		 * 4. Clear parent cache to save memory
		 * 
		 * PERFORMANCE TARGET: < 10ms for 1M voxels
		 */
		void CacheNode::split()
		{
			// Safety checks
			if (hasChildren)
			{
				std::cerr << "WARNING: Attempting to split node that already has children" << std::endl;
				return;
			}

			if (!cache || cache->empty())
			{
				std::cerr << "WARNING: Attempting to split node with no voxels" << std::endl;
				return;
			}

			// STEP 1: Create 8 child nodes
			glm::vec3 center = (bounds.min + bounds.max) * 0.5f;

			for (int i = 0; i < 8; ++i)
			{
				AABB childBounds = getChildBounds(i);
				children[i] = std::make_unique<CacheNode>(childBounds, memManager);
			}

			// STEP 2: Distribute voxels to children
			// Sort by octant for cache efficiency

			std::vector<Voxel> octantBuckets[8];

			// Pre-allocate buckets (average case: ~125k voxels  per octant)
			for (int i = 0; i < 8; ++i)
			{
				octantBuckets[i].reserve(cache->size() / 8);
			}

			// Distribute voxels
			for (const auto& voxel : *cache)
			{
				int octant = getOctant(voxel.position);

				if (octant >= 0 && octant < 8)
				{
					octantBuckets[octant].push_back(voxel);
				}
				else
				{
					std::cerr << "WARNING: Voxel outside node bounds during split" << std::endl;
				}
			}

			// Add buckets to children (batch operation for efficiency
			for (int i = 0; i < 8; ++i)
			{
				if (!octantBuckets[i].empty() && children[i])
				{
					children[i]->addVoxels(octantBuckets[i]);
				}
			}

			// STEP 3: Generate cliff notes IMMEDIATELY
			// This is CRITICAL - cliff notes must exist before parent cache is cleared
			generateCliffNotes();

			// STEP 4: Clear parent cache to save memory
			if (memManager)
			{
				memManager->deallocateCache(cache);
			}
			else
			{
				delete cache;
			}
			cache = nullptr;

			// STEP 5: Mark as branch node
			hasChildren = true;

			// Voxel count remains the same (sum of children)
		}

		/**
		 * Generate cliff notes from children
		 * 
		 * ALGORITHM: Downsample to 512 representative voxels
		 * 
		 * STRATEGY:
		 * - Take every Nth voxel to get uniform sampling
		 * - Alternatively: Could use spatial clustering, color quantization, etc.
		 * - Simple is fast: skip factor works well in practice
		 * 
		 * PERFORMANCE TARGET: < 5ms
		 */
		void CacheNode::generateCliffNotes()
		{
			if (!hasChildren)
			{
				std::cerr << "ERROR: Cannot generate cliff notes for leaf node" << std::endl;
				return;
			}

			if (cliffNotes)
			{
				std::cerr << "WARNING: Cliff notes already exist" << std::endl;
				return;
			}

			// STEP 1: Allocate cliff notes vector
			if (memManager)
			{
				cliffNotes = memManager->allocateCache();
			}
			else
			{
				cliffNotes = new std::vector<Voxel>();
			}

			cliffNotes->reserve(CLIFF_NOTES_SIZE);

			// STEP 2: Count total voxels in all children
			size_t totalVoxels = 0;
			for (const auto& child : children)
			{
				if (child)
				{
					totalVoxels += child->getVoxelCount();
				}
			}

			if (totalVoxels == 0)
			{
				std::cerr << "WARNING: No voxels in children for cliff notes" << std::endl;
				return;
			}

			// STEP 3: Calculate skip factor
			// We want ~512 voxels total from potentially millions
			size_t skipFactor = std::max(size_t(1), totalVoxels / CLIFF_NOTES_SIZE);

			// STEP 4: Sample voxels from each child
			size_t sampledCount = 0;

			for (const auto& child : children)
			{
				if (!child || sampledCount >= CLIFF_NOTES_SIZE) break;

				// Get all voxels from this child (recursive - gets from cache or cliff notes)
				std::vector<Voxel> childVoxels = child->getVoxelsInRegion(child->getBounds());

				// Sample every Nth voxel
				for (size_t i = 0; i < childVoxels.size() && sampledCount < CLIFF_NOTES_SIZE; i += skipFactor)
				{
					cliffNotes->push_back(childVoxels[i]);
					sampledCount++;
				}
			}

			// STEP 5: If we didn't get enough samples, lower skip factor
			if (sampledCount < CLIFF_NOTES_SIZE / 2)
			{
				std::cerr << "WARNING: Only sampled " << sampledCount << " voxels for cliff notes" << std::endl;
			}

			// Optional: Sort cliff notes by position for better cache locality during extraction
			// std::sort(cliffNotes->begin(), cliffNotes->end());
		}

		/**
		 * Calculate which octant a position belongs to
		 * 
		 * Octant numbering (binary):
		 * 0 = 000 = min corner (x-, y-, z-)
		 * 1 = 001 = (x-, y-, z+)
		 * 2 = 010 = (x-, y+, z-)
		 * 3 = 011 = (x-, y+, z+)
		 * 4 = 100 = (x+, y-, z-)
		 * 5 = 101 = (x+, y-, z+)
		 * 6 = 110 = (x+, y+, z-)
		 * 7 = 111 = max corner (x+, y+, z+)
		 */
		int CacheNode::getOctant(const glm::vec3& position) const
		{
			glm::vec3 center = (bounds.min + bounds.max) * 0.5f;

			int octant = 0;

			if (position.x >= center.x) octant |= 4; // Set bit 2
			if (position.y >= center.y) octant |= 2; // Set bit 1
			if (position.z >= center.z) octant |= 1; // Set bit 0

			return octant;
		}

		/**
		 * Get bounds for child octant
		 */
		AABB CacheNode::getChildBounds(int octant) const
		{
			glm::vec3 center = (bounds.min + bounds.max) * 0.5f;
			AABB childBounds;

			// Decode octant bits to determine which corner
			childBounds.min.x = (octant & 4) ? center.x : bounds.min.x;
			childBounds.max.x = (octant & 4) ? bounds.max.x : center.x;

			childBounds.min.y = (octant & 2) ? center.y : bounds.min.y;
			childBounds.max.y = (octant & 2) ? bounds.max.y : center.y;

			childBounds.min.z = (octant & 1) ? center.z : bounds.min.z;
			childBounds.max.z = (octant & 1) ? bounds.max.z : center.z;

			return childBounds;
		}

		//=============================================================================
		// FAST VOXEL STORAGE IMPLEMENTATION
		//=============================================================================

		/**
		 * Constructor
		 * Initialize octree with root node covering world bounds
		 */
		FastVoxelStorage::FastVoxelStorage(const Config& cfg)
			: config(cfg)
		{
			// Initialize memory manager
			memManager = std::make_unique<VoxelMemoryManager>(config.memoryConfig);

			// Setup world bounds
			float halfSize = config.worldSize * 0.5f;
			worldBounds.min = glm::vec3(-halfSize);
			worldBounds.max = glm::vec3(halfSize);

			// Create root node
			root = std::make_unique<CacheNode>(worldBounds, memManager.get());

			// Initialize stats
			stats.totalVoxels.Store(0);
			stats.totalNodes.Store(1); // Root node
			stats.leafNodes.Store(1);
			stats.branchNodes.Store(0);
		}

		/**
		 * Destructor
		 * Cleanup happens automatically via unique_ptr
		 */
		FastVoxelStorage::~FastVoxelStorage()
		{
			// Root node cleanup is automatic
		}

		//-----------------------------------------------------------------------------
		// VOXEL OPERATIONS
		//-----------------------------------------------------------------------------

		/**
		 * Add single voxel
		 * Wrapper for convenience
		 */
		void FastVoxelStorage::addVoxel(const glm::vec3& position, uint32_t color)
		{
			if (!worldBounds.contains(position))
			{
				std::cerr << "WARNING: Voxel outside world bounds, ignoring" << std::endl;
				return;
			}

			Voxel voxel(position, color);

			if (root)
			{
				root->addVoxel(voxel);

				if (!deferStatsUpdates)
				{
					stats.totalVoxels.FetchAdd(1);
				}
			}
		}

		/**
		 * Add batch of voxels
		 * 
		 * OPTIMIZATION: Use beginBatch()/endBatch() for large operations
		 * to defer stats updates
		 */
		void FastVoxelStorage::addVoxels(const std::vector<std::pair<glm::vec3, uint32_t>>& voxels)
		{
			if (voxels.empty() || !root) return;

			// Convert to Voxel structs
			std::vector<Voxel> voxelArray;
			voxelArray.reserve(voxels.size());

			for (const auto& [pos, color] : voxels)
			{
				if (worldBounds.contains(pos))
				{
					voxelArray.emplace_back(pos, color);
				}
			}

			// Batch add
			root->addVoxels(voxelArray);
			
			// Update stats
			if (!deferStatsUpdates)
			{
				stats.totalVoxels.FetchAdd(voxelArray.size());
			}
		}

		/**
		 * Begin batch operation
		 * Defers stats updates for performance
		 */
		void FastVoxelStorage::beginBatch()
		{
			deferStatsUpdates = true;
		}

		/**
		 * End batch operation
		 * Updates all deferred stats
		 */
		void FastVoxelStorage::endBatch()
		{
			deferStatsUpdates = false;
			updateTreeStats();
		}

		/**
		 * Clear all voxels
		 * Resets tree to single root node
		 */
		void FastVoxelStorage::clear()
		{
			LockGuard lock(storageMutex);

			// Recreate root node
			root = std::make_unique<CacheNode>(worldBounds, memManager.get());

			// Reset stats
			stats.totalVoxels.Store(0);
			stats.totalNodes.Store(1);
			stats.leafNodes.Store(1);
			stats.branchNodes.Store(0);
			stats.maxDepth = 0;
		}

		//-----------------------------------------------------------------------------
		// FACE EXTRACTION (PRIMARY RENDER PATH)
		//-----------------------------------------------------------------------------

		/**
		 * Extract visible faces for rendering
		 * 
		 * PRIMARY RENDER PATH - Called every frame
		 * 
		 * CRITICAL PERFORMANCE PATH
		 */
		FaceBatch FastVoxelStorage::extractVisibleFaces(
			const Frustum& frustum,
			const glm::vec3& cameraPos,
			int screenWidth,
			int screenHeight,
			const glm::mat4& viewProj) const
		{
			FaceBatch batch;

			// Reserve space to minimize reallocations
			// Typical visible set: 100k-1M faces
			batch.reserve(100000);

			if (root)
			{
				// Recursive extraction with frustum culling and LOD
				root->extractFaces(batch, frustum, cameraPos,
								   screenWidth, screenHeight, viewProj);
			}

			// CRITICAL: Sort faces for greedy meshing
			// This enables O(n) greedy meshing algorithm
			batch.sortOptimal();

			return batch;
		}

		/**
		 * Extract faces in specific bounds
		 * Used for predictive loading
		 */
		FaceBatch FastVoxelStorage::extractFacesInBounds(
			const AABB& bounds,
			const glm::vec3& cameraPos,
			int screenWidth,
			int screenHeight,
			const glm::mat4& viewProj) const
		{
			FaceBatch batch;
			batch.reserve(50000);

			if (root && worldBounds.intersects(bounds))
			{
				// Create fake frustum that encompasses bounds
				// For now, extract all and rely on bounds check
				// TODO: Create actual frustum from bounds

				// Get all voxels in bounds
				auto voxels = getVoxelsInRegion(bounds);

				// Create temporary node to extract faces
				CacheNode tempNode(bounds, nullptr);
				// Note: This is simplified - in production, we'd want
				// to traverse the actual tree within bounds
			}

			batch.sortOptimal();
			return batch;
		}

		/**
		 * Get voxels in region
		 * Delegates to root node
		 */
		std::vector<Voxel> FastVoxelStorage::getVoxelsInRegion(const AABB& region) const
		{
			if (root)
			{
				return root->getVoxelsInRegion(region);
			}
			return std::vector<Voxel>();
		}

		//-----------------------------------------------------------------------------
		// STATISTICS
		//-----------------------------------------------------------------------------

		/**
		 * Update tree statistics
		 * Recursively traverses tree
		 */
		void FastVoxelStorage::updateTreeStats()
		{
			stats.totalVoxels.Store(0);
			stats.totalNodes.Store(0);
			stats.leafNodes.Store(0);
			stats.branchNodes.Store(0);
			stats.maxDepth = 0;

			if (root)
			{
				updateNodeStats(root.get(), 0);
			}
		}

		/**
		 * Recursive stats update
		 */
		void FastVoxelStorage::updateNodeStats(CacheNode* node, uint32_t depth)
		{
			if (!node) return;

			stats.totalNodes.FetchAdd(1);
			stats.maxDepth = std::max(stats.maxDepth, depth);

			if (node->isLeaf())
			{
				stats.leafNodes.FetchAdd(1);
				stats.totalVoxels.FetchAdd(node->getVoxelCount());
			}
			else
			{
				stats.branchNodes.FetchAdd(1);

				// Recurse to children
				for (const auto& child : node->getChildren())
				{
					if (child)
					{
						updateNodeStats(child.get(), depth + 1);
					}
				}
			}
		}

	} // namespace FastVoxel

} // namespace VoxelEngine