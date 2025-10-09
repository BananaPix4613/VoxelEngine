#include "VoxelStorage.h"
#include <algorithm>
#include <cassert>
#include <cstring>

namespace VoxelEngine
{

	namespace Core
	{

		// ============================================================================
		// Chunk Implementation
		// ============================================================================

		void Chunk::ensureDecompressed() const
		{
			if (hasFlag(COMPRESSED) && compressedData && !voxels)
			{
				LockGuard lock(const_cast<Mutex&>(compressionMutex));

				// Double-check after acquiring lock
				if (hasFlag(COMPRESSED) && compressedData && !voxels)
				{
					// Allocate voxel data
					const_cast<Chunk*>(this)->voxels = std::make_unique<VoxelType[]>(VOXEL_COUNT);

					// Decompress data
					if (ChunkCompressor::decompress(*compressedData, voxels.get(), VOXEL_COUNT))
					{
						// Successfully decompressed
						const_cast<Chunk*>(this)->compressedData.reset();
						const_cast<Chunk*>(this)->clearFlag(COMPRESSED);
					}
					else
					{
						// Decompression failed - fill with air as fallback
						std::fill(voxels.get(), voxels.get() + VOXEL_COUNT, VoxelTypes::AIR);
						const_cast<Chunk*>(this)->compressedData.reset();
						const_cast<Chunk*>(this)->clearFlag(COMPRESSED);
					}
				}
			}
		}

		Chunk::Chunk(const ChunkPos& pos)
			: position(pos)
			, voxels(std::make_unique<VoxelType[]>(VOXEL_COUNT))
			, compressionMutex()
		{
			// Initialize with air
			std::fill(voxels.get(), voxels.get() + VOXEL_COUNT, VoxelTypes::AIR);
			setFlag(EMPTY);
		}

		void Chunk::setVoxel(const LocalPos& pos, VoxelType type)
		{
			// Ensure data is decompressed for modification
			ensureDecompressed();

			if (voxels)
			{
				voxels[pos.toIndex()] = type;
				setFlag(DIRTY_MESH | DIRTY_LIGHT | MODIFIED);
				version++;

				// Check if chunk becomes empty
				if (type == VoxelTypes::AIR)
				{
					// Quick check if entire chunk might be empty
					bool isEmpty = true;
					for (size_t i = 0; i < VOXEL_COUNT && isEmpty; ++i)
					{
						if (voxels[i] != VoxelTypes::AIR)
						{
							isEmpty = false;
						}
					}

					if (isEmpty)
					{
						setFlag(EMPTY);
					}
					else
					{
						clearFlag(EMPTY);
					}
				}
				else
				{
					clearFlag(EMPTY);
				}
			}
		}

		VoxelType Chunk::getVoxelSafe(int x, int y, int z) const
		{
			// Bounds checking
			if (x < 0 || x >= CHUNK_SIZE ||
				y < 0 || y >= CHUNK_SIZE ||
				z < 0 || z >= CHUNK_SIZE)
			{
				return VoxelTypes::AIR;
			}

			return getVoxel(LocalPos(static_cast<uint8_t>(x),
									 static_cast<uint8_t>(y),
									 static_cast<uint8_t>(z)));
		}

		void Chunk::fill(VoxelType type)
		{
			std::fill(voxels.get(), voxels.get() + VOXEL_COUNT, type);

			// Update flags
			if (type == VoxelTypes::AIR)
			{
				setFlag(EMPTY);
			}
			else
			{
				clearFlag(EMPTY);
			}

			setFlag(DIRTY_MESH | DIRTY_LIGHT | MODIFIED);
			version++;
		}

		void Chunk::fillRegion(const LocalPos& min, const LocalPos& max, VoxelType type)
		{
			bool hasNonAir = false;

			for (uint8_t y = min.pos.y; y <= max.pos.y; ++y)
			{
				for (uint8_t z = min.pos.z; z <= max.pos.z; ++z)
				{
					for (uint8_t x = min.pos.x; x <= max.pos.x; ++x)
					{
						LocalPos pos(x, y, z);
						voxels[pos.toIndex()] = type;

						if (type != VoxelTypes::AIR)
						{
							hasNonAir = true;
						}
					}
				}
			}

			// Update empty flag if we added non-air blocks
			if (hasNonAir)
			{
				clearFlag(EMPTY);
			}

			setFlag(DIRTY_MESH | DIRTY_LIGHT | MODIFIED);
			version++;
		}

		VoxelType Chunk::getNeighborVoxel(int x, int y, int z) const
		{
			// Check if coordinates are within this chunk
			if (x >= 0 && x < CHUNK_SIZE &&
				y >= 0 && y < CHUNK_SIZE &&
				z >= 0 && z < CHUNK_SIZE)
			{
				return getVoxelSafe(x, y, z);
			}

			// Determine which neighbor chunk we need
			int neighborIndex = -1;
			int localX = x, localY = y, localZ = z;

			if (x < 0)
			{
				neighborIndex = 0; // -X neighbor
				localX = CHUNK_SIZE - 1;
			}
			else if (x >= CHUNK_SIZE)
			{
				neighborIndex = 1; // +X neighbor
				localX = 0;
			}
			else if (y < 0)
			{
				neighborIndex = 2; // -Y neighbor
				localY = CHUNK_SIZE - 1;
			}
			else if (y >= CHUNK_SIZE)
			{
				neighborIndex = 3; // +Y neighbor
				localY = 0;
			}
			else if (z < 0)
			{
				neighborIndex = 4; // -Z neighbor
				localZ = CHUNK_SIZE - 1;
			}
			else if (z >= CHUNK_SIZE)
			{
				neighborIndex = 5; // +Z neighbor
				localZ = 0;
			}

			// Get voxel from neighbor chunk
			if (neighborIndex >= 0 && neighbors[neighborIndex])
			{
				return neighbors[neighborIndex]->getVoxelSafe(localX, localY, localZ);
			}

			return VoxelTypes::AIR; // No neighbor chunk loaded
		}

		void Chunk::compress()
		{
			if (hasFlag(COMPRESSED) || !voxels)
				return;

			// Use chunk compression system
			auto compressedData = ChunkCompressor::compressOptimal(voxels.get(), VOXEL_COUNT);

			if (compressedData && ChunkCompressor::getCompressionRatio(*compressedData) < 0.9f)
			{
				// Store compressed data and free original
				this->compressedData = std::move(compressedData);
				voxels.reset(); // Free the uncompressed data
				setFlag(COMPRESSED);
			}
		}

		void Chunk::decompress()
		{
			if (!hasFlag(COMPRESSED) || !compressedData)
				return;

			// Allocate space for decompressed data
			voxels = std::make_unique<VoxelType[]>(VOXEL_COUNT);

			// Decompress the data
			if (ChunkCompressor::decompress(*compressedData, voxels.get(), VOXEL_COUNT))
			{
				// Free compressed data and clear flag
				compressedData.reset();
				clearFlag(COMPRESSED);
			}
			else
			{
				// Decompression failed - this is a serious error
				voxels.reset();
				// Keep compressed flag set to indicate error state
			}
		}

		float Chunk::getCompressionRatio() const
		{
			if (hasFlag(COMPRESSED) && compressedData)
			{
				return ChunkCompressor::getCompressionRatio(*compressedData);
			}
			return 1.0f; // uncompressed
		}

		size_t Chunk::getMemoryUsage() const
		{
			size_t baseSize = sizeof(Chunk);

			if (hasFlag(COMPRESSED) && compressedData)
			{
				// Use compressed data size
				baseSize += ChunkCompressor::getMemoryUsage(*compressedData);
			}
			else
			{
				// Use full uncompressed size
				baseSize += sizeof(VoxelType) * VOXEL_COUNT;
			}

			return baseSize;
		}

		CompressionStats Chunk::getCompressionStats() const
		{
			ensureDecompressed();
			if (voxels)
			{
				return ChunkCompressor::analyzeChunk(voxels.get(), VOXEL_COUNT);
			}
			return CompressionStats{};
		}

		// ============================================================================
		// VoxelStorage Implementation
		// ============================================================================

		VoxelStorage::VoxelStorage()
		{
			// Initialize default voxel properties
			voxelProperties.resize(VoxelTypes::USER_TYPE_START);

			// Air
			voxelProperties[VoxelTypes::AIR] = VoxelProperties{
				.isOpaque = false,
				.isSolid = false,
				.isLiquid = false,
				.color = 0x000000,
				.density = 0.0f
			};

			// Stone
			voxelProperties[VoxelTypes::STONE] = VoxelProperties{
				.isOpaque = true,
				.isSolid = true,
				.isLiquid = false,
				.color = 0xFF808080,
				.density = 2.5f
			};

			// Dirt
			voxelProperties[VoxelTypes::DIRT] = VoxelProperties{
				.isOpaque = true,
				.isSolid = true,
				.isLiquid = false,
				.color = 0xFF8B4513,
				.density = 1.8f
			};

			// Grass
			voxelProperties[VoxelTypes::GRASS] = VoxelProperties{
				.isOpaque = true,
				.isSolid = true,
				.isLiquid = false,
				.color = 0xFF228B22,
				.density = 1.6f
			};

			// Water
			voxelProperties[VoxelTypes::WATER] = VoxelProperties{
				.isOpaque = false,
				.isSolid = false,
				.isLiquid = true,
				.color = 0x80ADD8E6,
				.density = 1.0f
			};

			// Initialize new statistics (these are already initialized to 0 by Atomic constructor)
			// stats.compressionsSaved = 0;  // Already initialized by Atomic<size_t>
			// stats.decompressions = 0;     // Already initialized by Atomic<size_t>
		}

		VoxelType VoxelStorage::getVoxel(const VoxelPos& pos) const
		{
			ChunkPos chunkPos = pos.toChunk();
			LocalPos localPos = pos.toLocal();

			LockGuard lock(chunkMutex);

			auto it = chunks.find(chunkPos);
			if (it == chunks.end())
			{
				return VoxelTypes::AIR;
			}

			return it->second->getVoxel(localPos);
		}

		void VoxelStorage::setVoxel(const VoxelPos& pos, VoxelType type)
		{
			ChunkPos chunkPos = pos.toChunk();
			LocalPos localPos = pos.toLocal();

			LockGuard lock(chunkMutex);

			Chunk* chunk = getOrCreateChunk(chunkPos);
			chunk->setVoxel(localPos, type);

			stats.voxelModifications++;

			// Update neighbors if this voxel is on a chunk boundary
			if (localPos.isOnBoundary())
			{
				updateChunkNeighbors(chunkPos);
			}
		}

		void VoxelStorage::setVoxels(const std::vector<std::pair<VoxelPos, VoxelType>>& voxels)
		{
			LockGuard lock(chunkMutex);

			// Group voxels by chunk for efficiency
			std::unordered_map<ChunkPos, std::vector<std::pair<LocalPos, VoxelType>>> chunkVoxels;

			for (const auto& [pos, type] : voxels)
			{
				ChunkPos chunkPos = pos.toChunk();
				LocalPos localPos = pos.toLocal();
				chunkVoxels[chunkPos].emplace_back(localPos, type);
			}

			// Set voxels chunk by chunk
			for (const auto& [chunkPos, voxelList] : chunkVoxels)
			{
				Chunk* chunk = getOrCreateChunk(chunkPos);

				for (const auto& [localPos, type] : voxelList)
				{
					chunk->setVoxel(localPos, type);
				}

				stats.voxelModifications.FetchAdd(voxelList.size());
				updateChunkNeighbors(chunkPos);
			}
		}

		bool VoxelStorage::raycast(const Ray& ray, float maxDistance, VoxelPos& hitPos, glm::vec3& hitNormal) const
		{
			// 3D DDA algorithm for voxel raycast
			glm::vec3 pos = ray.origin;
			glm::vec3 dir = ray.direction;

			// Current voxel position
			VoxelPos voxelPos(
				static_cast<int32_t>(std::floor(pos.x)),
				static_cast<int32_t>(std::floor(pos.y)),
				static_cast<int32_t>(std::floor(pos.z))
			);

			// Step direction
			int stepX = (dir.x > 0) ? 1 : -1;
			int stepY = (dir.y > 0) ? 1 : -1;
			int stepZ = (dir.z > 0) ? 1 : -1;

			// Calculate delta distances
			float deltaDistX = (dir.x == 0) ? 1e30f : std::abs(1.0f / dir.x);
			float deltaDistY = (dir.y == 0) ? 1e30f : std::abs(1.0f / dir.y);
			float deltaDistZ = (dir.z == 0) ? 1e30f : std::abs(1.0f / dir.z);

			// Calculate initial side distances
			float sideDistX, sideDistY, sideDistZ;

			if (dir.x < 0)
			{
				sideDistX = (pos.x - voxelPos.pos.x) * deltaDistX;
			}
			else
			{
				sideDistX = (voxelPos.pos.x + 1.0f - pos.x) * deltaDistX;
			}

			if (dir.y < 0)
			{
				sideDistY = (pos.y - voxelPos.pos.y) * deltaDistY;
			}
			else
			{
				sideDistY = (voxelPos.pos.y + 1.0f - pos.y) * deltaDistY;
			}

			if (dir.z < 0)
			{
				sideDistZ = (pos.z - voxelPos.pos.z) * deltaDistZ;
			}
			else
			{
				sideDistZ = (voxelPos.pos.z + 1.0f - pos.z) * deltaDistZ;
			}

			// Track which side was hit for normal calculation
			int hitSide = 0; // 0=X, 1=Y, 2=Z
			bool hitNegative = false;

			float distance = 0.0f;

			// DDA loop
			while (distance < maxDistance)
			{
				// Check current voxel
				VoxelType voxelType = getVoxel(voxelPos);
				if (voxelType != VoxelTypes::AIR && getVoxelProperties(voxelType).isSolid)
				{
					hitPos = voxelPos;

					// Calculate hit normal based on which side was hit
					hitNormal = glm::vec3(0, 0, 0);
					if (hitSide == 0) // X side
					{
						hitNormal.x = hitNegative ? 1.0f : -1.0f;
					}
					else if (hitSide == 1) // Y side
					{
						hitNormal.y = hitNegative ? 1.0f : -1.0f;
					}
					else // Z side
					{
						hitNormal.z = hitNegative ? 1.0f : -1.0f;
					}

					return true;
				}

				// Move to next voxel
				if (sideDistX < sideDistY && sideDistX < sideDistZ)
				{
					voxelPos.pos.x += stepX;
					distance = sideDistX;
					sideDistX += deltaDistX;
					hitSide = 0;
					hitNegative = (stepX < 0);
				}
				else if (sideDistY < sideDistZ)
				{
					voxelPos.pos.y += stepY;
					distance = sideDistY;
					sideDistY += deltaDistY;
					hitSide = 1;
					hitNegative = (stepY < 0);
				}
				else
				{
					voxelPos.pos.z += stepZ;
					distance = sideDistZ;
					sideDistZ += deltaDistZ;
					hitSide = 2;
					hitNegative = (stepZ < 0);
				}
			}

			return false; // No hit within max distance
		}

		Chunk* VoxelStorage::getChunk(const ChunkPos& pos)
		{
			LockGuard lock(chunkMutex);

			auto it = chunks.find(pos);
			return (it != chunks.end()) ? it->second.get() : nullptr;
		}

		const Chunk* VoxelStorage::getChunk(const ChunkPos& pos) const
		{
			LockGuard lock(chunkMutex);

			auto it = chunks.find(pos);
			return (it != chunks.end()) ? it->second.get() : nullptr;
		}

		Chunk* VoxelStorage::getOrCreateChunk(const ChunkPos& pos)
		{
			auto it = chunks.find(pos);
			if (it != chunks.end())
			{
				return it->second.get();
			}

			return createChunk(pos);
		}

		Chunk* VoxelStorage::createChunk(const ChunkPos& pos)
		{
			LockGuard lock(chunkMutex);

			// Check if chunk already exists
			auto it = chunks.find(pos);
			if (it != chunks.end())
			{
				return it->second.get();
			}

			// Create new chunk
			auto chunk = std::make_unique<Chunk>(pos);
			Chunk* chunkPtr = chunk.get();

			chunks[pos] = std::move(chunk);
			stats.chunksLoaded++;

			// Update neighbors
			updateChunkNeighbors(pos);
			
			return chunkPtr;
		}

		void VoxelStorage::removeChunk(const ChunkPos& pos)
		{
			LockGuard lock(chunkMutex);

			auto it = chunks.find(pos);
			if (it == chunks.end())
				return;

			// Clear neighbor pointers
			Chunk* chunk = it->second.get();
			for (int i = 0; i < 6; ++i)
			{
				if (chunk->getNeighbor(i))
				{
					chunk->getNeighbor(i)->setNeighbor((i % 2 == 0) ? i + 1 : i - 1, nullptr);
				}
			}

			stats.chunksLoaded--;
			chunks.erase(it);
		}

		bool VoxelStorage::hasChunk(const ChunkPos& pos) const
		{
			LockGuard lock(chunkMutex);
			return chunks.find(pos) != chunks.end();
		}

		std::vector<ChunkPos> VoxelStorage::getLoadedChunks() const
		{
			LockGuard lock(chunkMutex);

			std::vector<ChunkPos> result;
			result.reserve(chunks.size());

			for (const auto& [pos, chunk] : chunks)
			{
				result.push_back(pos);
			}

			return result;
		}

		std::vector<ChunkPos> VoxelStorage::getChunksInRange(const ChunkPos& center, int radius) const
		{
			LockGuard lock(chunkMutex);

			std::vector<ChunkPos> result;

			for (const auto& [pos, chunk] : chunks)
			{
				if (pos.manhattanDistance(center) <= radius)
				{
					result.push_back(pos);
				}
			}

			return result;
		}

		void VoxelStorage::updateChunkNeighbors(const ChunkPos& pos)
		{
			auto it = chunks.find(pos);
			if (it == chunks.end())
				return;

			Chunk* chunk = it->second.get();

			// Neighbor positions: -X, +X, -Y, +Y, -Z, +Z
			ChunkPos neighborPositions[6] = {
				ChunkPos(pos.pos.x - 1, pos.pos.y, pos.pos.z),     // -X
				ChunkPos(pos.pos.x + 1, pos.pos.y, pos.pos.z),     // +X
				ChunkPos(pos.pos.x, pos.pos.y - 1, pos.pos.z),     // -Y
				ChunkPos(pos.pos.x, pos.pos.y + 1, pos.pos.z),     // +Y
				ChunkPos(pos.pos.x, pos.pos.y, pos.pos.z - 1),     // -Z
				ChunkPos(pos.pos.x, pos.pos.y, pos.pos.z + 1)      // +Z
			};

			// Update this chunk's neighbors
			for (int i = 0; i < 6; ++i)
			{
				auto neighborIt = chunks.find(neighborPositions[i]);
				if (neighborIt != chunks.end())
				{
					chunk->setNeighbor(i, neighborIt->second.get());
					// Update the neighbor's pointer back to this chunk
					int oppositeDirection = (i % 2 == 0) ? i + 1 : i - 1;
					neighborIt->second->setNeighbor(oppositeDirection, chunk);
				}
				else
				{
					chunk->setNeighbor(i, nullptr);
				}
			}
		}

		VoxelType VoxelStorage::registerVoxelType(const VoxelProperties& properties)
		{
			VoxelType newType = static_cast<VoxelType>(voxelProperties.size());
			voxelProperties.push_back(properties);
			return newType;
		}

		const VoxelProperties& VoxelStorage::getVoxelProperties(VoxelType type) const
		{
			assert(type < voxelProperties.size());
			return voxelProperties[type];
		}

		void VoxelStorage::setVoxelProperties(VoxelType type, const VoxelProperties& properties)
		{
			if (type >= voxelProperties.size())
			{
				voxelProperties.resize(type + 1);
			}
			voxelProperties[type] = properties;
		}

		void VoxelStorage::compressInactiveChunks(int inactiveThreshold)
		{
			LockGuard lock(chunkMutex);

			for (auto& [pos, chunk] : chunks)
			{
				if (!chunk->hasFlag(Chunk::COMPRESSED) && !chunk->hasFlag(Chunk::MODIFIED))
				{
					chunk->compress();
					if (chunk->hasFlag(Chunk::COMPRESSED))
					{
						stats.chunksCompressed++;
					}
				}
			}
		}

		void VoxelStorage::compressChunk(const ChunkPos& pos)
		{
			LockGuard lock(chunkMutex);

			auto it = chunks.find(pos);
			if (it != chunks.end())
			{
				Chunk* chunk = it->second.get();
				if (!chunk->hasFlag(Chunk::COMPRESSED))
				{
					size_t oldMemory = chunk->getMemoryUsage();
					chunk->compress();

					if (chunk->hasFlag(Chunk::COMPRESSED))
					{
						size_t newMemory = chunk->getMemoryUsage();
						size_t saved = oldMemory > newMemory ? oldMemory - newMemory : 0;

						stats.chunksCompressed++;
						stats.compressionsSaved.FetchAdd(saved);
					}
				}
			}
		}

		void VoxelStorage::decompressChunk(const ChunkPos& pos)
		{
			LockGuard lock(chunkMutex);

			auto it = chunks.find(pos);
			if (it != chunks.end())
			{
				Chunk* chunk = it->second.get();
				if (chunk->hasFlag(Chunk::COMPRESSED))
				{
					chunk->decompress();
					stats.decompressions++;

					if (!chunk->hasFlag(Chunk::COMPRESSED))
					{
						stats.chunksCompressed--;
					}
				}
			}
		}

		void VoxelStorage::clear()
		{
			LockGuard lock(chunkMutex);

			chunks.clear();
			stats.chunksLoaded = 0;
			stats.chunksCompressed = 0;
			stats.totalMemoryUsage = 0;
			stats.voxelModifications = 0;
			stats.compressionsSaved = 0;
			stats.decompressions = 0;
		}

		VoxelStorage::CompressionReport VoxelStorage::getCompressionReport() const
		{
			LockGuard lock(chunkMutex);

			CompressionReport report;

			for (const auto& [pos, chunk] : chunks)
			{
				report.totalChunks++;

				if (chunk->hasFlag(Chunk::COMPRESSED))
				{
					report.compressedChunks++;
					// Note: Would need to store format info in compressed data to track format usage
				}

				report.uncompressedSize += Chunk::VOXEL_COUNT * sizeof(VoxelType);
				report.compressedSize += chunk->getMemoryUsage() - sizeof(Chunk);
			}

			if (report.uncompressedSize > 0)
			{
				report.averageCompressionRatio = static_cast<float>(report.compressedSize) / report.uncompressedSize;
			}

			return report;
		}

	} // namespace Core

} // namespace VoxelEngine