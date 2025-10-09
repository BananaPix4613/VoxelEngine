#include "FastVoxelStorage.h"
#include "platform/FileSystem.h"
#include <algorithm>
#include <chrono>
#include <iostream>
#include <queue>
#include <stack>
#include <unordered_set>

namespace VoxelEngine
{

	namespace FastVoxel
	{

		// CacheNode Implementation

		CacheNode::CacheNode(const AABB& nodeBounds, VoxelMemoryManager* manager)
			: bounds(nodeBounds)
			, cache(nullptr)
			, cliffNotes(nullptr)
			, hasChildren(false)
			, voxelCount(0)
			, version(0)
			, memManager(manager) {}

		CacheNode::~CacheNode()
		{
			if (cache && memManager)
			{
				memManager->deallocateCache(cache);
			}
			if (cliffNotes && memManager)
			{
				memManager->deallocateCache(cliffNotes);
			}
		}

		// Voxel Operations

		bool CacheNode::addVoxel(const Voxel& voxel)
		{
			WriteLockGuard lock(rwLock);

			// Check if voxel is within bounds
			if (!bounds.contains(voxel.position))
			{
				return false;
			}

			if (hasChildren)
			{
				// Route to appropriate child
				int octant = getOctant(voxel.position);
				if (!children[octant])
				{
					// Create child node with appropriate bounds
					glm::vec3 center = (bounds.min + bounds.max) * 0.5f;
					AABB childBounds;

					// Calculate child bounds based on octant
					childBounds.min.x = (octant & 1) ? center.x : bounds.min.x;
					childBounds.max.x = (octant & 1) ? bounds.max.x : center.x;
					childBounds.min.y = (octant & 2) ? center.y : bounds.min.y;
					childBounds.max.y = (octant & 2) ? bounds.max.y : center.y;
					childBounds.min.z = (octant & 4) ? center.z : bounds.min.z;
					childBounds.max.z = (octant & 4) ? bounds.max.z : center.z;

					children[octant] = std::make_unique<CacheNode>(childBounds, memManager);
				}

				if (children[octant]->addVoxel(voxel))
				{
					voxelCount++;
					version++;
					return true;
				}
				return false;
			}

			// Add to cache
			auto* voxelCache = getOrCreateCache();
			if (!voxelCache) return false;

			voxelCache->push_back(voxel);
			voxelCount++;
			version++;

			// Check if we need to split
			if (needsSplit())
			{
				split();
			}

			return true;
		}

		void CacheNode::addVoxels(const std::vector<Voxel>& voxels)
		{
			WriteLockGuard lock(rwLock);

			if (hasChildren)
			{
				// Sort voxels by octant for efficient batching
				std::array<std::vector<Voxel>, 8> octantVoxels;

				for (const auto& voxel : voxels)
				{
					if (bounds.contains(voxel.position))
					{
						int octant = getOctant(voxel.position);
						octantVoxels[octant].push_back(voxel);
					}
				}

				// Add to children
				for (int i = 0; i < 8; ++i)
				{
					if (!octantVoxels[i].empty())
					{
						if (!children[i])
						{
							// Create child node
							glm::vec3 center = (bounds.min + bounds.max) * 0.5f;
							AABB childBounds;

							childBounds.min.x = (i & 1) ? center.x : bounds.min.x;
							childBounds.max.x = (i & 1) ? bounds.max.x : center.x;
							childBounds.min.y = (i & 2) ? center.y : bounds.min.y;
							childBounds.max.y = (i & 2) ? bounds.max.y : center.y;
							childBounds.min.z = (i & 4) ? center.z : bounds.min.z;
							childBounds.max.z = (i & 4) ? bounds.max.z : center.z;

							children[i] = std::make_unique<CacheNode>(childBounds, memManager);
						}

						children[i]->addVoxels(octantVoxels[i]);
						voxelCount += octantVoxels[i].size();
					}
				}
			}
			else
			{
				auto* voxelCache = getOrCreateCache();
				if (!voxelCache) return;

				// Reserve space for efficiency
				voxelCache->reserve(voxelCache->size() + voxels.size());

				for (const auto& voxel : voxels)
				{
					if (bounds.contains(voxel.position))
					{
						voxelCache->push_back(voxel);
						voxelCount++;
					}
				}

				if (needsSplit())
				{
					split();
				}
			}

			version++;
		}

		bool CacheNode::removeVoxel(const glm::vec3& position)
		{
			WriteLockGuard lock(rwLock);

			if (!bounds.contains(position))
			{
				return false;
			}

			if (hasChildren)
			{
				int octant = getOctant(position);
				if (children[octant] && children[octant]->removeVoxel(position))
				{
					voxelCount--;
					version++;

					// Try to merge if children have few voxels
					tryMerge();
					return true;
				}
				return false;
			}

			if (cache)
			{
				auto it = std::remove_if(cache->begin(), cache->end(),
										 [position](const Voxel& v) {
											 return glm::length(v.position - position) < 0.001f;
										 });

				if (it != cache->end())
				{
					cache->erase(it, cache->end());
					voxelCount--;
					version++;
					return true;
				}
			}

			return false;
		}

		const Voxel* CacheNode::getVoxel(const glm::vec3& position) const
		{
			ReadLockGuard lock(rwLock);

			if (!bounds.contains(position))
			{
				return nullptr;
			}

			if (hasChildren)
			{
				int octant = getOctant(position);
				if (children[octant])
				{
					return children[octant]->getVoxel(position);
				}
				return nullptr;
			}

			if (cache)
			{
				for (const auto& voxel : *cache)
				{
					if (glm::length(voxel.position - position) < 0.001f)
					{
						return &voxel;
					}
				}
			}

			return nullptr;
		}

		std::vector<Voxel> CacheNode::getVoxelsInRegion(const AABB& region) const
		{
			ReadLockGuard lock(rwLock);
			std::vector<Voxel> result;

			if (!bounds.intersects(region))
			{
				return result;
			}

			if (hasChildren)
			{
				for (const auto& child : children)
				{
					if (child)
					{
						auto childVoxels = child->getVoxelsInRegion(region);
						result.insert(result.end(), childVoxels.begin(), childVoxels.end());
					}
				}
			}
			else if (cache)
			{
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

		// Node Management

		void CacheNode::split()
		{
			if (hasChildren || !cache || cache->size() <= CACHE_LIMIT)
			{
				return;
			}

			// Mark as having children
			hasChildren = true;

			// Sort voxels by octant
			std::array<std::vector<Voxel>, 8> octantVoxels;
			glm::vec3 center = (bounds.min + bounds.max) * 0.5f;

			for (const auto& voxel : *cache)
			{
				int octant = getOctant(voxel.position);
				octantVoxels[octant].push_back(voxel);
			}

			// Create children and distribute voxels
			for (int i = 0; i < 8; ++i)
			{
				if (!octantVoxels[i].empty())
				{
					AABB childBounds;
					childBounds.min.x = (i & 1) ? center.x : bounds.min.x;
					childBounds.max.x = (i & 1) ? bounds.max.x : center.x;
					childBounds.min.y = (i & 2) ? center.y : bounds.min.y;
					childBounds.max.y = (i & 2) ? bounds.max.y : center.y;
					childBounds.min.z = (i & 4) ? center.z : bounds.min.z;
					childBounds.max.z = (i & 4) ? bounds.max.z : center.z;

					children[i] = std::make_unique<CacheNode>(childBounds, memManager);
					children[i]->addVoxels(octantVoxels[i]);
				}
			}

			// Clear original cache and deallocate
			if (memManager)
			{
				memManager->deallocateCache(cache);
			}
			cache = nullptr;

			// Generate cliff notes
			generateCliffNotes();

			version++;
		}

		void CacheNode::tryMerge()
		{
			if (!hasChildren)
			{
				return;
			}

			// Count total voxels in children
			size_t totalChildVoxels = 0;
			for (const auto& child : children)
			{
				if (child)
				{
					totalChildVoxels += child->getVoxelCount();
				}
			}

			// Merge if total is below threshold
			if (totalChildVoxels < CACHE_LIMIT / 4)  // 25% threshold
			{
				// Collect all voxels from children
				auto* newCache = memManager ? memManager->allocateCache(totalChildVoxels) : nullptr;
				if (!newCache) return;

				for (auto& child : children)
				{
					if (child)
					{
						auto childVoxels = child->getVoxelsInRegion(bounds);
						newCache->insert(newCache->end(), childVoxels.begin(), childVoxels.end());
						child.reset();  // Delete child
					}
				}

				cache = newCache;
				hasChildren = false;
				voxelCount = newCache->size();
				version++;

				// Clear cliff notes as they're no longer needed
				if (cliffNotes && memManager)
				{
					memManager->deallocateCache(cliffNotes);
					cliffNotes = nullptr;
				}
			}
		}

		void CacheNode::generateCliffNotes()
		{
			if (!hasChildren)
			{
				return;
			}

			// Allocate cliff notes buffer
			if (!cliffNotes && memManager)
			{
				cliffNotes = memManager->allocateCache(CLIFF_NOTES_SIZE);
			}

			if (!cliffNotes) return;

			cliffNotes->clear();

			// Simple downsampling - take representative voxels
			size_t skipFactor = std::max(size_t(1), voxelCount / CLIFF_NOTES_SIZE);
			size_t counter = 0;

			for (const auto& child : children)
			{
				if (child)
				{
					auto childVoxels = child->getVoxelsInRegion(bounds);
					for (size_t i = 0; i < childVoxels.size(); i += skipFactor)
					{
						if (cliffNotes->size() >= CLIFF_NOTES_SIZE) break;
						cliffNotes->push_back(childVoxels[i]);
					}
				}
			}
		}

		void CacheNode::clear()
		{
			WriteLockGuard lock(rwLock);

			if (cache && memManager)
			{
				memManager->deallocateCache(cache);
				cache = nullptr;
			}

			if (cliffNotes && memManager)
			{
				memManager->deallocateCache(cliffNotes);
				cliffNotes = nullptr;
			}

			for (auto& child : children)
			{
				child.reset();
			}

			hasChildren = false;
			voxelCount = 0;
			version++;
		}

		// Face Extraction

		void CacheNode::extractFaces(FaceBatch& batch, int lodLevel) const
		{
			ReadLockGuard lock(rwLock);

			if (lodLevel > 0 && cliffNotes)
			{
				// Use cliff notes for LOD
				for (const auto& voxel : *cliffNotes)
				{
					for (int axis = 0; axis < 6; ++axis)
					{
						if (isFaceExposed(voxel, static_cast<FaceAxis>(axis)))
						{
							batch.addFace(createPackedFace(voxel, static_cast<FaceAxis>(axis)));
						}
					}
				}
			}
			else
			{
				extractFacesRecursive(batch, lodLevel);
			}
		}

		void CacheNode::extractFacesCulled(FaceBatch& batch, const Frustum& frustum, int lodLevel) const
		{
			ReadLockGuard lock(rwLock);

			// Early exit if completely outside frustum
			auto intersection = frustum.containsAABB(bounds);
			if (intersection == Frustum::OUTSIDE)
			{
				return;
			}

			// If completely inside, no need to check children
			if (intersection == Frustum::INSIDE)
			{
				extractFaces(batch, lodLevel);
				return;
			}

			// Partial intersection - check children
			if (hasChildren)
			{
				for (const auto& child : children)
				{
					if (child)
					{
						child->extractFacesCulled(batch, frustum, lodLevel);
					}
				}
			}
			else
			{
				extractFaces(batch, lodLevel);
			}
		}

		// LOD Support

		bool CacheNode::shouldUseCliffNotes(const glm::mat4& mvp, float screenHeight) const
		{
			if (!hasCliffNotes()) return false;

			// Project bounds to screen space
			glm::vec4 corners[8] = {
				glm::vec4(bounds.min.x, bounds.min.y, bounds.min.z, 1.0f),
				glm::vec4(bounds.max.x, bounds.min.y, bounds.min.z, 1.0f),
				glm::vec4(bounds.min.x, bounds.max.y, bounds.min.z, 1.0f),
				glm::vec4(bounds.max.x, bounds.max.y, bounds.min.z, 1.0f),
				glm::vec4(bounds.min.x, bounds.min.y, bounds.max.z, 1.0f),
				glm::vec4(bounds.max.x, bounds.min.y, bounds.max.z, 1.0f),
				glm::vec4(bounds.min.x, bounds.max.y, bounds.max.z, 1.0f),
				glm::vec4(bounds.max.x, bounds.max.y, bounds.max.z, 1.0f)
			};

			float minY = 1.0f, maxY = -1.0f;
			for (const auto& corner : corners)
			{
				glm::vec4 projected = mvp * corner;
				if (projected.w > 0)
				{
					float y = projected.y / projected.w;
					minY = std::min(minY, y);
					maxY = std::max(maxY, y);
				}
			}

			float screenSize = (maxY - minY) * 0.5f * screenHeight;
			return screenSize < 100.0f;  // Use cliff notes if smaller than 100 pixels
		}

		// Memory Management
		
		size_t CacheNode::getMemoryUsage() const
		{
			size_t size = sizeof(CacheNode);

			if (cache)
			{
				size += sizeof(std::vector<Voxel>) + cache->capacity() * sizeof(Voxel);
			}

			if (cliffNotes)
			{
				size += sizeof(std::vector<Voxel>) + cliffNotes->capacity() * sizeof(Voxel);
			}

			for (const auto& child : children)
			{
				if (child)
				{
					size += child->getMemoryUsage();
				}
			}

			return size;
		}

		// Private Helpers

		int CacheNode::getOctant(const glm::vec3& pos) const
		{
			glm::vec3 center = (bounds.min + bounds.max) * 0.5f;
			int octant = 0;
			if (pos.x >= center.x) octant |= 1;
			if (pos.y >= center.y) octant |= 2;
			if (pos.z >= center.z) octant |= 4;
			return octant;
		}

		void CacheNode::extractFacesRecursive(FaceBatch& batch, int lodLevel) const
		{
			if (hasChildren)
			{
				for (const auto& child : children)
				{
					if (child) child->extractFacesRecursive(batch, lodLevel);
				}
			}
			else if (cache)
			{
				// Build a local spatial hash for O(1) neighbor checks
				std::unordered_set<glm::ivec3> voxelSet;
				for (const auto& v : *cache)
				{
					voxelSet.insert(glm::ivec3(v.position));
				}

				// Track faces per axis for debugging
				std::array<int, 6> facesPerAxis = { 0 };

				for (const auto& voxel : *cache)
				{
					glm::ivec3 pos(voxel.position);

					static const glm::ivec3 offsets[6] = {
						{-1,0,0}, {1,0,0}, {0,-1,0}, {0,1,0}, {0,0,-1}, {0,0,1}
					};

					for (int axis = 0; axis < 6; ++axis)
					{
						if (voxelSet.find(pos + offsets[axis]) == voxelSet.end())
						{
							batch.addFace(createPackedFace(voxel, static_cast<FaceAxis>(axis)));
							facesPerAxis[axis]++;
						}
					}
				}

				// Debug output
				static bool once = false;
				if (!once && cache->size() > 0)
				{
					std::cout << "Face extraction from cache with " << cache->size() << " voxels:" << std::endl;
					std::cout << "  -X: " << facesPerAxis[0] << ", +X: " << facesPerAxis[1] << std::endl;
					std::cout << "  -Y: " << facesPerAxis[2] << ", +Y: " << facesPerAxis[3] << std::endl;
					std::cout << "  -Z: " << facesPerAxis[4] << ", +Z: " << facesPerAxis[5] << std::endl;
					once = true;
				}
			}
		}

		bool CacheNode::isFaceExposed(const Voxel& voxel, FaceAxis axis) const
		{
			// Calculate neighbor position
			glm::vec3 neighborPos = voxel.position;

			switch (axis)
			{
				case AXIS_NEG_X: neighborPos.x -= 1.0f; break;
				case AXIS_POS_X: neighborPos.x += 1.0f; break;
				case AXIS_NEG_Y: neighborPos.y -= 1.0f; break;
				case AXIS_POS_Y: neighborPos.y += 1.0f; break;
				case AXIS_NEG_Z: neighborPos.z -= 1.0f; break;
				case AXIS_POS_Z: neighborPos.z += 1.0f; break;
			}

			// Face is exposed if no voxel at neighbor position
			return getVoxel(neighborPos) == nullptr;
		}

		PackedFace CacheNode::createPackedFace(const Voxel& voxel, FaceAxis axis) const
		{
			// Ensure band value is correct for the axis
			float bandCoord;

			switch (axis)
			{
				case AXIS_NEG_X:
					// Left face is at the voxel's X position
					bandCoord = voxel.position.x;
					break;
				case AXIS_POS_X:
					// Right face is at voxel's X position + 1
					bandCoord = voxel.position.x + 1.0f;
					break;
				case AXIS_NEG_Y:
					// Bottom face is at voxel's Y position
					bandCoord = voxel.position.y;
					break;
				case AXIS_POS_Y:
					// Top face is at voxel's Y position + 1
					bandCoord = voxel.position.y + 1.0f;
					break;
				case AXIS_NEG_Z:
					// Back face is at voxel's Z position
					bandCoord = voxel.position.z;
					break;
				case AXIS_POS_Z:
					// Front face is at voxel's Z position + 1
					bandCoord = voxel.position.z + 1.0f;
					break;
			}

			// Convert world position to band coordinates
			uint8_t band = static_cast<uint8_t>(std::floor(bandCoord));

			// Calculate in-plane coordinates
			uint8_t posX, posY;

			switch (axis)
			{
				case AXIS_NEG_X:
				case AXIS_POS_X:
					posX = static_cast<uint8_t>(voxel.position.z);
					posY = static_cast<uint8_t>(voxel.position.y);
					break;
				case AXIS_NEG_Y:
				case AXIS_POS_Y:
					posX = static_cast<uint8_t>(voxel.position.x);
					posY = static_cast<uint8_t>(voxel.position.z);
					break;
				case AXIS_NEG_Z:
				case AXIS_POS_Z:
					posX = static_cast<uint8_t>(voxel.position.x);
					posY = static_cast<uint8_t>(voxel.position.y);
					break;
			}

			return PackedFace(axis, band, posY, posX, voxel.color);
		}

		std::vector<Voxel>* CacheNode::getOrCreateCache()
		{
			if (!cache && memManager)
			{
				cache = memManager->allocateCache(CACHE_LIMIT);
			}
			return cache;
		}

		// FastVoxelStorage Implementation

		FastVoxelStorage::FastVoxelStorage(const Config& cfg)
			: config(cfg)
			, workerPool(nullptr)
		{
			// Initialize memory manager
			VoxelMemoryManager::PoolConfig memConfig;
			memoryManager = std::make_unique<VoxelMemoryManager>(memConfig);

			// Create root node
			float halfSize = config.worldSize * 0.5f;
			worldBounds.min = glm::vec3(-halfSize);
			worldBounds.max = glm::vec3(halfSize);
			root = std::make_unique<CacheNode>(worldBounds, memoryManager.get());

			stats.totalNodes = 1;  // Include the root node

			// Initialize worker pool for parallel operations
			uint32_t threadCount = Thread::GetHardwareConcurrency();
			if (threadCount > 1)
				threadCount -= 1; // Reserve one for main thread

			threadCount = std::max(2u, std::min(threadCount, 8u)); // Between 2-8 threads

			std::cout << "Initializing FastVoxelStorage with " << threadCount
				<< " worker threads" << std::endl;

			workerPool = new ThreadPool(threadCount);
			workerPool->SetThreadPriority(ThreadPriority::Normal);
			workerPool->Start();
		}

		FastVoxelStorage::~FastVoxelStorage()
		{
			// Clean shutdown
			if (workerPool)
			{
				workerPool->Stop();
				workerPool->WaitForAll();
				delete workerPool;
				workerPool = nullptr;
			}

			clear();
		}

		// Voxel Operations

		void FastVoxelStorage::addVoxel(const glm::vec3& position, uint32_t color)
		{
			Voxel voxel(position, color);
			if (root->addVoxel(voxel))
			{
				stats.totalVoxels.FetchAdd(1);
				markDirty(root.get());
				
				// Only update stats if not in batch mode
				if (!deferStatsUpdates)
				{
					updateTreeStats();
				}
			}
		}

		void FastVoxelStorage::addVoxels(const std::vector<std::pair<glm::vec3, uint32_t>>& voxels)
		{
			std::vector<Voxel> voxelData;
			voxelData.reserve(voxels.size());

			for (const auto& [pos, color] : voxels)
			{
				voxelData.emplace_back(pos, color);
			}

			// Add voxels to tree
			root->addVoxels(voxelData);
			stats.totalVoxels.FetchAdd(voxelData.size());
			markDirty(root.get());
			
			// Only update stats if not in batch mode
			if (!deferStatsUpdates)
			{
				updateTreeStats();

				// Debug: Print stats after large batch
				static size_t lastPrintVoxels = 0;
				size_t currentVoxels = stats.totalVoxels.Load();
				if (currentVoxels - lastPrintVoxels > 10000)
				{
					std::cout << "  [Storage] Voxels: " << currentVoxels
						<< ", Nodes: " << stats.totalNodes.Load()
						<< ", Leaves: " << stats.leafNodes.Load() << std::endl;
					lastPrintVoxels = currentVoxels;
				}
			}
		}

		bool FastVoxelStorage::removeVoxel(const glm::vec3& position)
		{
			if (root->removeVoxel(position))
			{
				stats.totalVoxels.FetchSub(1);
				markDirty(root.get());
				updateTreeStats();
				return true;
			}
			return false;
		}

		const Voxel* FastVoxelStorage::getVoxel(const glm::vec3& position) const
		{
			return root->getVoxel(position);
		}

		bool FastVoxelStorage::setVoxelColor(const glm::vec3& position, uint32_t color)
		{
			// Remove and re-add with new color
			if (removeVoxel(position))
			{
				addVoxel(position, color);
				return true;
			}
			return false;
		}

		// Face Extraction

		FaceBatch FastVoxelStorage::extractAllFaces() const
		{
			auto start = std::chrono::high_resolution_clock::now();

			FaceBatch batch;
			batch.reserve(stats.totalVoxels.Load() * 3);  // Estimate ~3 faces per voxel

			root->extractFaces(batch, 0);
			batch.sortOptimal();  // Critical for ultra-fast greedy meshing

			auto end = std::chrono::high_resolution_clock::now();
			auto duration = std::chrono::duration<double>(end - start).count();
			stats.lastFaceExtractionTime.Store(batch.size());
			stats.facesExtracted.Store(batch.size());

			return batch;
		}

		FaceBatch FastVoxelStorage::extractVisibleFaces(const Frustum& frustum) const
		{
			FaceBatch batch;
			batch.reserve(stats.totalVoxels.Load() * 2);  // Estimate fewer faces due to culling

			root->extractFacesCulled(batch, frustum, 0);
			batch.sortOptimal();

			return batch;
		}

		FaceBatch FastVoxelStorage::extractVisibleFaces(const Frustum& frustum, const glm::vec3& center, float radius) const
		{
			FaceBatch batch;
			batch.reserve(stats.totalVoxels.Load() * 2);

			// Create expanded bounding box around center point
			AABB expandedBounds;
			expandedBounds.min = center - glm::vec3(radius);
			expandedBounds.max = center + glm::vec3(radius);

			// Helper to recursively extract faces in expanded region
			std::function<void(const CacheNode*)> extractInRegion = [&](const CacheNode* node) {
				if (!node) return;

				// Check if node intersects with expanded bounds
				if (!node->getBounds().intersects(expandedBounds))
					return;

				// Check frustum culling
				auto intersection = frustum.containsAABB(node->getBounds());
				if (intersection == Frustum::OUTSIDE)
					return;

				// If leaf node, extract faces
				if (node->isLeaf())
				{
					node->extractFaces(batch, 0);
				}
				else
				{
					// Recurse to children
					for (const auto& child : node->getChildren())
					{
						if (child) extractInRegion(child.get());
					}
				}
				};

			extractInRegion(root.get());
			batch.sortOptimal();

			return batch;
		}

		FaceBatch FastVoxelStorage::extractFacesLOD(const glm::vec3& cameraPos, const Frustum& frustum) const
		{
			FaceBatch batch;
			batch.reserve(stats.totalVoxels.Load() * 2);

			// Recursively extract faces with LOD selection
			std::function<void(const CacheNode*, int)> extractWithLOD = [&](const CacheNode* node, int parentLOD) {
				if (!node) return;

				// Check frustum culling
				auto intersection = frustum.containsAABB(node->getBounds());
				if (intersection == Frustum::OUTSIDE)
					return;

				// Calculate distance free camera to node center
				glm::vec3 nodeCenter = (node->getBounds().min + node->getBounds().max) * 0.5f;
				float distance = glm::length(nodeCenter - cameraPos);

				// Determine LOD level based on distance
				int lodLevel = 0;
				if (distance > 500.0f)
					lodLevel = 3;      // Furthest - lowest detail
				else if (distance > 200.0f)
					lodLevel = 2;      // Far
				else if (distance > 100.0f)
					lodLevel = 1;      // Medium
				else
					lodLevel = 0;      // Close - highest detail

				// If node has cliff notes and LOD level warrants it, use cliff notes
				if (lodLevel > 0 && node->hasCliffNotes() && !node->isLeaf())
				{
					node->extractFaces(batch, lodLevel);
				}
				else if (node->isLeaf())
				{
					// Leaf node - extract at appropriate LOD
					node->extractFaces(batch, lodLevel);
				}
				else
				{
					// Internal node - recurse to children
					for (const auto& child : node->getChildren())
					{
						if (child) extractWithLOD(child.get(), lodLevel);
					}
				}
				};

			extractWithLOD(root.get(), 0);
			batch.sortOptimal();

			return batch;
		}

		FaceBatch FastVoxelStorage::extractFacesInBounds(const AABB& bounds) const
		{
			FaceBatch batch;
			batch.reserve(10000); // Estimate

			// Recursively extract faces from nodes that intersect bounds
			std::function<void(const CacheNode*)> extractInBounds = [&](const CacheNode* node) {
				if (!node) return;

				// Check if node intersects with query bounds
				if (!node->getBounds().intersects(bounds))
					return;

				// If leaf node, extract faces for voxels in bounds
				if (node->isLeaf())
				{
					auto voxels = node->getVoxelsInRegion(bounds);

					// Build spatial hash for exposed face detection
					std::unordered_set<glm::ivec3> voxelSet;
					for (const auto& v : voxels)
					{
						voxelSet.insert(glm::ivec3(v.position));
					}

					// Extract exposed faces
					static const glm::ivec3 offsets[6] = {
						{-1,0,0}, {1,0,0}, {0,-1,0}, {0,1,0}, {0,0,-1}, {0,0,1}
					};

					for (const auto& voxel : voxels)
					{
						glm::ivec3 pos(voxel.position);

						for (int axis = 0; axis < 6; ++axis)
						{
							glm::ivec3 neighborPos = pos + offsets[axis];

							// Check if neighbor exists in this local set or query globally
							bool hasNeighbor = (voxelSet.find(neighborPos) != voxelSet.end()) ||
								(getVoxel(glm::vec3(neighborPos)) != nullptr);

							if (!hasNeighbor)
							{
								batch.addFace(node->createPackedFace(voxel, static_cast<FaceAxis>(axis)));
							}
						}
					}
				}
				else
				{
					// Recurse to children
					for (const auto& child : node->getChildren())
					{
						if (child) extractInBounds(child.get());
					}
				}
				};

			extractInBounds(root.get());
			batch.sortOptimal();

			return batch;
		}

		// Other Operations

		void FastVoxelStorage::fillRegion(const AABB& region, uint32_t color)
		{
			// Generate voxels to fill region
			std::vector<std::pair<glm::vec3, uint32_t>> voxels;

			for (float x = region.min.x; x <= region.max.x; x += 1.0f)
			{
				for (float y = region.min.y; y <= region.max.y; y += 1.0f)
				{
					for (float z = region.min.z; z <= region.max.z; z += 1.0f)
					{
						voxels.emplace_back(glm::vec3(x, y, z), color);
					}
				}
			}

			addVoxels(voxels);
		}

		void FastVoxelStorage::clearRegion(const AABB& region)
		{
			auto voxels = root->getVoxelsInRegion(region);
			for (const auto& voxel : voxels)
			{
				removeVoxel(voxel.position);
			}
		}

		std::vector<Voxel> FastVoxelStorage::queryRegion(const AABB& region) const
		{
			return root->getVoxelsInRegion(region);
		}

		void FastVoxelStorage::clear()
		{
			root->clear();
			stats.totalVoxels = 0;
			stats.totalNodes = 1;
			stats.leafNodes = 1;
		}

		// Statistics

		FastVoxelStorage::StorageStats FastVoxelStorage::getStats() const
		{
			StorageStats s;
			s.totalVoxels = stats.totalVoxels.Load();
			s.totalNodes = stats.totalNodes.Load();
			s.leafNodes = stats.leafNodes.Load();
			s.memoryUsed = root ? root->getMemoryUsage() : 0;

			// Calculate average utilization
			if (s.leafNodes > 0)
			{
				s.cacheUtilization = s.totalNodes > 0 ?
					(float)s.totalVoxels / (s.totalNodes * CacheNode::CACHE_LIMIT) * 100.0f : 0.0f;
			}

			return s;
		}

		void FastVoxelStorage::logStats() const
		{
			auto s = getStats();
			std::cout << "=== FastVoxelStorage Stats ===" << std::endl;
			std::cout << "Total Voxels: " << s.totalVoxels << std::endl;
			std::cout << "Total Nodes: " << s.totalNodes << std::endl;
			std::cout << "Leaf Nodes: " << s.leafNodes << std::endl;
			std::cout << "Memory Used: " << (s.memoryUsed / (1024 * 1024)) << " MB" << std::endl;
			std::cout << "Cache Utilization: " << s.cacheUtilization << "%" << std::endl;
			std::cout << "Last Face Extraction: " << stats.lastFaceExtractionTime.Load() << "s" << std::endl;
			std::cout << "Faces Extracted: " << stats.facesExtracted.Load() << std::endl;
		}

		void FastVoxelStorage::updateConfig(const Config& newConfig)
		{
			config = newConfig;

			// Revalidate world bounds if size changed
			if (config.worldSize != worldBounds.max.x * 2.0f)
			{
				float halfSize = config.worldSize * 0.5f;
				worldBounds.min = glm::vec3(-halfSize);
				worldBounds.max = glm::vec3(halfSize);
			}
		}

		// Private Helpers

		void FastVoxelStorage::extractFacesParallel(CacheNode* node, FaceBatch& batch, int lodLevel) const
		{
			// Collect all leaf nodes first
			std::vector<const CacheNode*> leafNodes;
			collectLeafNodes(leafNodes);

			// Extract from each leaf in parallel
			std::vector<FaceBatch> threadBatches(leafNodes.size());

#pragma omp parallel for
			for (size_t i = 0; i < leafNodes.size(); ++i)
			{
				leafNodes[i]->extractFaces(threadBatches[i], lodLevel);
			}

			// Merge batches
			for (auto& threadBatch : threadBatches)
			{
				batch.addFaces(std::move(threadBatch.getFaces()));
			}
		}

		void FastVoxelStorage::markDirty(CacheNode* node)
		{
			LockGuard lock(dirtyMutex);
			dirtyNodes.push_back(node);
		}

		void FastVoxelStorage::updateTreeStats()
		{
			// Recursively count all nodes and leaf nodes
			size_t totalNodes = 0;
			size_t leafNodes = 0;

			std::function<void(const CacheNode*)> countNodes = [&](const CacheNode* node) {
				if (!node) return;

				totalNodes++;

				if (node->isLeaf())
				{
					leafNodes++;
				}
				else
				{
					// Recurse to children
					for (const auto& child : node->getChildren())
					{
						if (child) countNodes(child.get());
					}
				}
				};

			countNodes(root.get());

			stats.totalNodes = totalNodes;
			stats.leafNodes = leafNodes;
		}

		size_t FastVoxelStorage::countAllNodes() const
		{
			size_t count = 0;

			std::function<void(const CacheNode*)> countRecursive = [&](const CacheNode* node) {
				if (!node) return;
				count++;

				if (!node->isLeaf())
				{
					for (const auto& child : node->getChildren())
					{
						if (child) countRecursive(child.get());
					}
				}
				};

			countRecursive(root.get());
			return count;
		}

		size_t FastVoxelStorage::countLeafNodes() const
		{
			size_t count = 0;

			std::function<void(const CacheNode*)> countRecursive = [&](const CacheNode* node) {
				if (!node) return;

				if (node->isLeaf())
				{
					count++;
				}
				else
				{
					for (const auto& child : node->getChildren())
					{
						if (child) countRecursive(child.get());
					}
				}
				};

			countRecursive(root.get());
			return count;
		}

		void FastVoxelStorage::optimizeTree()
		{
			std::cout << "Optimizing voxel tree..." << std::endl;

			auto startTime = std::chrono::high_resolution_clock::now();

			// Process any pending dirty nodes first
			processDirtyNodes();

			// Traverse tree and optimize each node
			size_t mergeCount = 0;
			size_t splitCount = 0;
			size_t cliffNotesGenerated = 0;

			std::function<void(CacheNode*)> optimizeRecursive = [&](CacheNode* node) {
				if (!node) return;

				if (!node->isLeaf())
				{
					// Recurse to children first (bottom-up optimization)
					for (auto& child : node->getChildren())
					{
						if (child) optimizeRecursive(child.get());
					}

					// Try to merge this node if children are small
					size_t childVoxelSum = 0;
					for (const auto& child : node->getChildren())
					{
						if (child) childVoxelSum += child->getVoxelCount();
					}

					if (childVoxelSum < CacheNode::CACHE_LIMIT * config.mergeFactor)
					{
						node->tryMerge();
						mergeCount++;
					}
					else if (config.generateCliffNotes && !node->hasCliffNotes())
					{
						// Generate cliff notes for large internal nodes
						node->generateCliffNotes();
						cliffNotesGenerated++;
					}
				}
				else if (node->needsSplit() && config.autoSplit)
				{
					// Leaf node that should be split
					node->split();
					splitCount++;
				}
				};

			optimizeRecursive(root.get());

			auto endTime = std::chrono::high_resolution_clock::now();
			auto duration = std::chrono::duration<double, std::milli>(endTime - startTime).count();

			std::cout << "Tree optimization complete in " << duration << "ms" << std::endl;
			std::cout << "  Merges: " << mergeCount << std::endl;
			std::cout << "  Splits: " << splitCount << std::endl;
			std::cout << "  Cliff notes generated: " << cliffNotesGenerated << std::endl;
		}

		void FastVoxelStorage::regenerateAllCliffNotes()
		{
			std::function<void(CacheNode*)> regenerate = [&](CacheNode* node) {
				if (!node) return;

				if (node->isLeaf()) return;

				// Regenerate cliff notes for this node
				node->generateCliffNotes();

				// Recurse to children
				for (auto& child : node->getChildren())
				{
					if (child) regenerate(child.get());
				}
				};
		}

		void FastVoxelStorage::collectLeafNodes(std::vector<const CacheNode*>& leafNodes) const
		{
			std::function<void(const CacheNode*)> collect = [&](const CacheNode* node) {
				if (!node) return;

				if (node->isLeaf())
				{
					leafNodes.push_back(node);
				}
				else
				{
					for (const auto& child : node->getChildren())
					{
						if (child) collect(child.get());
					}
				}
				};

			collect(root.get());
		}

		void FastVoxelStorage::defragmentMemory()
		{
			if (memoryManager)
			{
				memoryManager->defragmentPools();
			}
		}

		bool FastVoxelStorage::raycast(const Ray& ray, float maxDistance,
									   glm::vec3& hitPos, glm::vec3& hitNormal, uint32_t& hitColor) const
		{
			// DDA (Digital Differential Analyzer) algorithm
			glm::vec3 pos = ray.origin;
			glm::vec3 dir = glm::normalize(ray.direction);

			// Current voxel position
			glm::ivec3 voxel(std::floor(pos.x), std::floor(pos.y), std::floor(pos.z));

			// Step direction
			glm::ivec3 step(
				dir.x > 0 ? 1 : -1,
				dir.y > 0 ? 1 : -1,
				dir.z > 0 ? 1 : -1
			);

			// tDelta: how far along ray we must move to cross a voxel boundary
			glm::vec3 tDelta(
				std::abs(1.0f / dir.x),
				std::abs(1.0f / dir.y),
				std::abs(1.0f / dir.z)
			);

			// tMax: distance along ray to next voxel boundary
			glm::vec3 tMax;
			tMax.x = (dir.x > 0) ?
				((voxel.x + 1) - pos.x) / dir.x :
				(voxel.x - pos.x) / dir.x;
			tMax.y = (dir.y > 0) ?
				((voxel.y + 1) - pos.y) / dir.y :
				(voxel.y - pos.y) / dir.y;
			tMax.z = (dir.z > 0) ?
				((voxel.z + 1) - pos.z) / dir.z :
				(voxel.z - pos.z) / dir.z;

			float distance = 0.0f;
			glm::ivec3 normal(0);

			// Walk the ray
			while (distance < maxDistance)
			{
				// Check current voxel
				const Voxel* voxelData = getVoxel(glm::vec3(voxel));
				if (voxelData)
				{
					hitPos = glm::vec3(voxel) + glm::vec3(0.5f);
					hitNormal = glm::vec3(normal);
					hitColor = voxelData->color;
					return true;
				}

				// Step to next voxel
				if (tMax.x < tMax.y)
				{
					if (tMax.x < tMax.z)
					{
						voxel.x += step.x;
						distance = tMax.x;
						tMax.x += tDelta.x;
						normal = glm::ivec3(-step.x, 0, 0);
					}
					else
					{
						voxel.z += step.z;
						distance = tMax.z;
						tMax.z += tDelta.z;
						normal = glm::ivec3(0, 0, -step.z);
					}
				}
				else
				{
					if (tMax.y < tMax.z)
					{
						voxel.y += step.y;
						distance = tMax.y;
						tMax.y += tDelta.y;
						normal = glm::ivec3(0, -step.y, 0);
					}
					else
					{
						voxel.z += step.z;
						distance = tMax.z;
						tMax.z += tDelta.z;
						normal = glm::ivec3(0, 0, -step.z);
					}
				}

				// Check if outside world bounds
				if (!worldBounds.contains(glm::vec3(voxel)))
				{
					break;
				}
			}

			return false;
		}

		std::vector<Voxel> FastVoxelStorage::rayMarch(const Ray& ray, float maxDistance, float stepSize) const
		{
			std::vector<Voxel> voxels;
			glm::vec3 dir = glm::normalize(ray.direction);

			for (float t = 0; t < maxDistance; t += stepSize)
			{
				glm::vec3 pos = ray.origin + dir * t;
				const Voxel* voxel = getVoxel(pos);

				if (voxel)
				{
					voxels.push_back(*voxel);
				}
			}

			return voxels;
		}

		bool FastVoxelStorage::saveToFile(const std::string& filename) const
		{
			FilePtr file = FileSystem::Get().OpenFile(filename, FileMode::Write);
			if (!file)
			{
				std::cerr << "Failed to open file for writing: " << filename << std::endl;
				return false;
			}

			// Write header
			struct Header
			{
				char magic[8] = { 'V','O','X','E','L','F','S','T' };
				uint32_t version = 1;
				uint32_t nodeCount = 0;
				uint64_t voxelCount = 0;
				float worldSize = 0.0f;
			} header;

			header.nodeCount = stats.totalNodes.Load();
			header.voxelCount = stats.totalVoxels.Load();
			header.worldSize = config.worldSize;

			file->Write(&header, sizeof(Header));

			// Serialize tree structure
			std::function<void(const CacheNode*)> serializeNode = [&](const CacheNode* node) {
				if (!node) return;

				// Write node metadata
				struct NodeData
				{
					float boundsMin[3];
					float boundsMax[3];
					uint32_t voxelCount;
					bool hasChildren;
					bool hasCliffNotes;
				} nodeData;

				const AABB& bounds = node->getBounds();
				nodeData.boundsMin[0] = bounds.min.x;
				nodeData.boundsMin[1] = bounds.min.y;
				nodeData.boundsMin[2] = bounds.min.z;
				nodeData.boundsMax[0] = bounds.max.x;
				nodeData.boundsMax[1] = bounds.max.y;
				nodeData.boundsMax[2] = bounds.max.z;
				nodeData.voxelCount = node->getVoxelCount();
				nodeData.hasChildren = !node->isLeaf();
				nodeData.hasCliffNotes = node->hasCliffNotes();

				file->Write(&nodeData, sizeof(NodeData));

				// Write voxels if leaf
				if (node->isLeaf())
				{
					auto voxels = node->getVoxelsInRegion(bounds);
					for (const auto& voxel : voxels)
					{
						struct VoxelData
						{
							float pos[3];
							uint32_t color;
						} voxelData;

						voxelData.pos[0] = voxel.position.x;
						voxelData.pos[1] = voxel.position.y;
						voxelData.pos[2] = voxel.position.z;
						voxelData.color = voxel.color;

						file->Write(&voxelData, sizeof(VoxelData));
					}
				}
				else
				{
					// Recurse to children
					for (const auto& child : node->getChildren())
					{
						if (child) serializeNode(child.get());
					}
				}
				};

			serializeNode(root.get());
			file->Flush();

			return true;
		}

		bool FastVoxelStorage::loadFromFile(const std::string& filename)
		{
			FilePtr file = FileSystem::Get().OpenFile(filename, FileMode::Read);
			if (!file)
			{
				std::cerr << "Failed to open file for reading: " << filename << std::endl;
				return false;
			}

			// Read header
			struct Header
			{
				char magic[8];
				uint32_t version;
				uint32_t nodeCount;
				uint64_t voxelCount;
				float worldSize;
			} header;

			if (file->Read(&header, sizeof(Header)) != sizeof(Header))
			{
				std::cerr << "Failed to read header" << std::endl;
				return false;
			}

			// Verify magic
			if (std::memcmp(header.magic, "VOXELFST", 8) != 0)
			{
				std::cerr << "Invalid file format" << std::endl;
				return false;
			}

			// Clear existing data
			clear();

			// Update config
			config.worldSize = header.worldSize;
			float halfSize = config.worldSize * 0.5f;
			worldBounds.min = glm::vec3(-halfSize);
			worldBounds.max = glm::vec3(halfSize);

			// Collect all voxels and add them in batch
			std::vector<std::pair<glm::vec3, uint32_t>> allVoxels;
			allVoxels.reserve(header.voxelCount);

			// Stack for recursive deserialization
			struct NodeToRead
			{
				AABB bounds;
				bool hasChildren;
				uint32_t voxelCount;
			};

			std::stack<NodeToRead> nodeStack;

			// Read all nodes
			for (uint32_t i = 0; i < header.nodeCount; ++i)
			{
				struct NodeData
				{
					float boundsMin[3];
					float boundsMax[3];
					uint32_t voxelCount;
					bool hasChildren;
					bool hasCliffNotes;
				} nodeData;

				if (file->Read(&nodeData, sizeof(NodeData)) != sizeof(NodeData))
				{
					std::cerr << "Failed to read node data" << std::endl;
					return false;
				}

				AABB nodeBounds;
				nodeBounds.min = glm::vec3(nodeData.boundsMin[0], nodeData.boundsMin[1], nodeData.boundsMin[2]);
				nodeBounds.max = glm::vec3(nodeData.boundsMax[0], nodeData.boundsMax[1], nodeData.boundsMax[2]);

				if (!nodeData.hasChildren)
				{
					// Leaf node - read voxels
					for (uint32_t v = 0; v < nodeData.voxelCount; ++v)
					{
						struct VoxelData
						{
							float pos[3];
							uint32_t color;
						} voxelData;

						if (file->Read(&voxelData, sizeof(VoxelData)) != sizeof(VoxelData))
						{
							std::cerr << "Failed to read voxel data" << std::endl;
							return false;
						}

						glm::vec3 pos(voxelData.pos[0], voxelData.pos[1], voxelData.pos[2]);
						allVoxels.emplace_back(pos, voxelData.color);

						// Add in batches for efficiency
						if (allVoxels.size() >= 10000)
						{
							addVoxels(allVoxels);
							allVoxels.clear();
						}
					}
				}
				else
				{
					// Internal node with children - children will be read in subsequent iterations
					// The tree structure is implicitly reconstructed as we add voxels
					nodeStack.push({ nodeBounds, nodeData.hasChildren, nodeData.voxelCount });
				}
			}

			// Add remaining voxels
			if (!allVoxels.empty())
			{
				addVoxels(allVoxels);
			}

			std::cout << "Loaded " << header.voxelCount << " voxels from " << filename << std::endl;

			// Optimize tree structure after loading
			if (config.autoSplit || config.autoMerge)
			{
				optimizeTree();
			}

			return true;
		}

		void FastVoxelStorage::traverseDepthFirst(const std::function<void(CacheNode*)>& visitor)
		{
			std::function<void(CacheNode*)> traverse = [&](CacheNode* node) {
				if (!node) return;

				visitor(node);

				if (!node->isLeaf())
				{
					for (auto& child : node->getChildren())
					{
						if (child) traverse(child.get());
					}
				}
				};

			traverse(root.get());
		}

		void FastVoxelStorage::traverseBreadthFirst(const std::function<void(CacheNode*)>& visitor)
		{
			std::queue<CacheNode*> queue;
			queue.push(root.get());

			while (!queue.empty())
			{
				CacheNode* node = queue.front();
				queue.pop();

				if (!node) continue;

				visitor(node);

				if (!node->isLeaf())
				{
					for (auto& child : node->getChildren())
					{
						if (child) queue.push(child.get());
					}
				}
			}
		}

		void FastVoxelStorage::debugPrintTree() const
		{
			std::function<void(const CacheNode*, int)> print = [&](const CacheNode* node, int depth) {
				if (!node) return;

				std::string indent(depth * 2, ' ');
				std::cout << indent << "Node [" << depth << "] Voxels: " << node->getVoxelCount()
					<< " Bounds: [" << node->getBounds().min.x << "," << node->getBounds().min.y << ","
					<< node->getBounds().min.z << "] to ["
					<< node->getBounds().max.x << "," << node->getBounds().max.y << ","
					<< node->getBounds().max.z << "]" << std::endl;

				if (!node->isLeaf())
				{
					for (const auto& child : node->getChildren())
					{
						if (child) print(child.get(), depth + 1);
					}
				}
				};

			print(root.get(), 0);
		}

		int FastVoxelStorage::getTreeDepth() const
		{
			std::function<int(const CacheNode*)> getDepth = [&](const CacheNode* node) -> int {
				if (!node || node->isLeaf()) return 1;

				int maxChildDepth = 0;
				for (const auto& child : node->getChildren())
				{
					if (child)
					{
						maxChildDepth = std::max(maxChildDepth, getDepth(child.get()));
					}
				}

				return 1 + maxChildDepth;
				};

			return getDepth(root.get());
		}

		bool FastVoxelStorage::validateTree() const
		{
			bool valid = true;

			std::function<void(const CacheNode*)> validate = [&](const CacheNode* node) {
				if (!node) return;

				// Validate voxel count
				if (node->isLeaf())
				{
					// Leaf should have cache
					if (node->getVoxelCount() > CacheNode::CACHE_LIMIT)
					{
						std::cerr << "ERROR: Leaf node exceeds CACHE_LIMIT" << std::endl;
						valid = false;
					}
				}
				else
				{
					// Internal node should have children
					size_t childVoxelSum = 0;
					for (const auto& child : node->getChildren())
					{
						if (child)
						{
							childVoxelSum += child->getVoxelCount();
							validate(child.get());
						}
					}

					if (childVoxelSum != node->getVoxelCount())
					{
						std::cerr << "ERROR: Node voxel count mismatch" << std::endl;
						valid = false;
					}
				}
				};

			validate(root.get());
			return valid;
		}

		void FastVoxelStorage::verifyTreeState() const
		{
			size_t actualNodes = countAllNodes();
			size_t actualLeaves = countLeafNodes();
			size_t statsNodes = stats.totalNodes.Load();
			size_t statsLeaves = stats.leafNodes.Load();

			std::cout << "\n=== Tree Verification ===" << std::endl;
			std::cout << "Stats report: " << statsNodes << " nodes, " << statsLeaves << " leaves" << std::endl;
			std::cout << "Actual count: " << actualNodes << " nodes, " << actualLeaves << " leaves" << std::endl;

			if (actualNodes != statsNodes || actualLeaves != statsLeaves)
			{
				std::cerr << "WARNING: Tree stats are out of sync!" << std::endl;
				std::cerr << "  This indicates stats.update was not called properly" << std::endl;
			}
			else
			{
				std::cout << "Tree stats are CORRECT" << std::endl;
			}

			std::cout << "Tree depth: " << getTreeDepth() << std::endl;
			std::cout << "Root voxel count: " << root->getVoxelCount() << std::endl;
			std::cout << "Root is leaf: " << (root->isLeaf() ? "YES" : "NO") << std::endl;

			if (root->isLeaf() && root->getVoxelCount() > CacheNode::CACHE_LIMIT)
			{
				std::cerr << "ERROR: Root is a leaf with " << root->getVoxelCount()
					<< " voxels (exceeds limit of " << CacheNode::CACHE_LIMIT << ")" << std::endl;
				std::cerr << "  The split() method was not called or failed!" << std::endl;
			}

			std::cout << "========================\n" << std::endl;
		}

		CacheNode* FastVoxelStorage::findNodeForPosition(const glm::vec3& position)
		{
			return const_cast<CacheNode*>(static_cast<const FastVoxelStorage*>(this)->findNodeForPosition(position));
		}

		const CacheNode* FastVoxelStorage::findNodeForPosition(const glm::vec3& position) const
		{
			if (!root->getBounds().contains(position)) return nullptr;

			const CacheNode* current = root.get();

			while (!current->isLeaf())
			{
				int octant = current->getOctant(position);
				if (!current->getChildren()[octant]) return current;
				current = current->getChildren()[octant].get();
			}

			return current;
		}

		void FastVoxelStorage::optimizeNode(CacheNode* node)
		{
			if (!node) return;

			// Try to merge if node has children
			if (!node->isLeaf())
			{
				node->tryMerge();
			}

			// Regenerate cliff notes if needed
			if (node->getVoxelCount() > 0 && !node->hasCliffNotes())
			{
				node->generateCliffNotes();
			}
		}

		void FastVoxelStorage::processDirtyNodes()
		{
			LockGuard lock(dirtyMutex);

			for (auto* node : dirtyNodes)
			{
				if (node)
				{
					optimizeNode(node);
				}
			}

			dirtyNodes.clear();
		}

	} // namespace FastVoxel

} // namespace VoxelEngine