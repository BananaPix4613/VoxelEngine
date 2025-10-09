#pragma once
#include "EngineMath.h"
#include "VoxelStorage.h"
#include <vector>
#include <memory>
#include <array>
#include <bgfx/bgfx.h>

namespace VoxelEngine
{

	namespace Rendering
	{

		using namespace Core;

		// ============================================================================
		// Mesh Data Structures
		// ============================================================================

		// Vertex format for voxel meshes
		struct VoxelVertex
		{
			// Position (relative to chunk origin)
			float x, y, z;

			// Texture coordinates
			float u, v;

			// Normal (packed as uint32_t for efficiency)
			uint32_t normal;

			// Ambient occlusion and lighting (0-255 each)
			uint8_t ao;
			uint8_t skyLight;
			uint8_t blockLight;
			uint8_t padding;

			// Packed color for tinting
			uint32_t color;

			static void init()
			{
				s_vertexLayout
					.begin()
					.add(bgfx::Attrib::Position, 3, bgfx::AttribType::Float)
					.add(bgfx::Attrib::TexCoord0, 2, bgfx::AttribType::Float)
					.add(bgfx::Attrib::Normal, 4, bgfx::AttribType::Uint8, true)
					.add(bgfx::Attrib::Color0, 4, bgfx::AttribType::Uint8, true)
					.add(bgfx::Attrib::Color1, 4, bgfx::AttribType::Uint8, true)
					.end();
			}

			// Constructor
			/*VoxelVertex() = default;

			VoxelVertex(float x, float y, float z, float u, float v,
						uint32_t normal, uint8_t ao, uint32_t color)
				: x(x), y(y), z(z), u(u), v(v), normal(normal),
				ao(ao), skyLight(255), blockLight(0), padding(0), color(color) {}*/

			// Pack normal vector into uint32_t
			static uint32_t packNormal(float x, float y, float z);

			// Unpack normal from uint32_t
			static glm::vec3 unpackNormal(uint32_t packed);

			static bgfx::VertexLayout s_vertexLayout;
		};

		// Face directions
		enum FaceDirection : uint8_t
		{
			FACE_NEG_X = 0,  // Left
			FACE_POS_X = 1,  // Right
			FACE_NEG_Y = 2,  // Bottom
			FACE_POS_Y = 3,  // Top
			FACE_NEG_Z = 4,  // Back
			FACE_POS_Z = 5   // Front
		};

		// Mesh data for a chunk
		class ChunkMesh
		{
		public:
			// Separate buffers for different render passes
			struct MeshBuffer
			{
				std::vector<VoxelVertex> vertices;
				std::vector<uint32_t> indices;
				size_t vertexCount = 0;
				size_t indexCount = 0;

				void clear()
				{
					vertices.clear();
					indices.clear();
					vertexCount = 0;
					indexCount = 0;
				}

				void reserve(size_t vertexCap, size_t indexCap)
				{
					vertices.reserve(vertexCap);
					indices.reserve(indexCap);
				}

				bool empty() const { return vertices.empty(); }
			};

		private:
			ChunkPos position;

			// Different buffers for different material types
			MeshBuffer opaqueMesh;       // Solid blocks
			MeshBuffer transparentMesh;  // Glass, water, etc.
			MeshBuffer foliageMesh;      // Grass, leaves (needs alpha testing)

			// Mesh statistics
			uint32_t totalTriangles = 0;
			uint32_t totalVertices = 0;

			// Version to detect if mesh is stale
			uint32_t meshVersion = 0;
			uint32_t chunkVersion = 0;

		public:
			ChunkMesh(const ChunkPos& pos) : position(pos) {}

			// Get mesh buffers
			const MeshBuffer& getOpaqueMesh() const { return opaqueMesh; }
			const MeshBuffer& getTransparentMesh() const { return transparentMesh; }
			const MeshBuffer& getFoliageMesh() const { return foliageMesh; }

			MeshBuffer& getOpaqueMesh() { return opaqueMesh; }
			MeshBuffer& getTransparentMesh() { return transparentMesh; }
			MeshBuffer& getFoliageMesh() { return foliageMesh; }

			// Clear all mesh data
			void clear();

			// Check if mesh needs rebuild
			bool needsRebuild(uint32_t currentChunkVersion) const { return chunkVersion != currentChunkVersion; }

			// Update version
			void setVersion(uint32_t version) { chunkVersion = version; }

			uint32_t getVersion() const { return chunkVersion; }

			// Get statistics
			uint32_t getTriangleCount() const { return totalTriangles; }
			void setTriangleCount(uint32_t triangleCount) { totalTriangles = triangleCount; }
			uint32_t getVertexCount() const { return totalVertices; }
			void setVertexCount(uint32_t vertexCount) { totalVertices = vertexCount; }
			size_t getMemoryUsage() const;

			const ChunkPos& getPosition() const { return position; }
		};

		// ============================================================================
		// Mesh Generation Strategies
		// ============================================================================

		// Base class for different meshing algorithms
		class IMeshingStrategy
		{
		public:
			virtual ~IMeshingStrategy() = default;

			// Generate mesh for a chunk
			virtual void generateMesh(const Chunk* chunk, ChunkMesh& mesh) const = 0;

			// Get name for debugging/profiling
			virtual const char* getName() const = 0;
		};

		// Simple meshing - one quad per visible face
		class SimpleMesher : public IMeshingStrategy
		{
		private:
			const VoxelStorage* storage;

			// Helperto check if face is visible
			bool isFaceVisible(const Chunk* chunk, int x, int y, int z, FaceDirection dir) const;

			// Add a face to the mesh
			void addFace(ChunkMesh::MeshBuffer& buffer,
						 const LocalPos& pos,
						 FaceDirection dir,
						 VoxelType type,
						 uint32_t color) const;

		public:
			SimpleMesher(const VoxelStorage* storage) : storage(storage) {}

			void generateMesh(const Chunk* chunk, ChunkMesh& mesh) const override;
			const char* getName() const override { return "SimpleMesher"; }
		};

		// Greedy meshing - combine adjacent faces into larger quads
		class GreedyMesher : public IMeshingStrategy
		{
		private:
			const VoxelStorage* storage;

			// Mask for greedy meshing algorithm
			struct FaceMask
			{
				bool exists = false;
				VoxelType type = VoxelTypes::AIR;
				uint32_t color = 0xFFFFFFFF;
				uint8_t ao[4] = { 255, 255, 255, 255 }; // AO for 4 corners
				uint8_t skyLight = 255;
				uint8_t blockLight = 0;

				bool canMerge(const FaceMask& other) const;

				void interpolateWith(const FaceMask& other, float weight);
			};

			// Slice handling
			VoxelType getVoxelAtSlicePos(const Chunk* chunk,
										 FaceDirection dir,
										 int u, int v, int w) const;

			uint8_t calculateSliceAO(const Chunk* chunk,
									 FaceDirection dir,
									 int u, int v, int w,
									 int corner) const;

			void buildSliceMask(const Chunk* chunk,
								FaceDirection dir,
								int slicePos,
								FaceMask mask[CHUNK_SIZE][CHUNK_SIZE]) const;
			
			// Quad generation
			void generateQuadsFromMask(ChunkMesh& mesh,
									   FaceDirection dir,
									   int slicePos,
									   FaceMask mask[CHUNK_SIZE][CHUNK_SIZE]) const;

			void generateMergedQuad(ChunkMesh& mesh,
									FaceDirection dir,
									int slicePos,
									int u, int v,
									int width, int height,
									const FaceMask& faceMask) const;

			// Generate mesh for one slice
			void meshSlice(ChunkMesh& mesh,
						   const Chunk* chunk,
						   FaceDirection dir,
						   int slicePos) const;

		public:
			GreedyMesher(const VoxelStorage* storage) : storage(storage)
			{
			}

			void generateMesh(const Chunk* chunk, ChunkMesh& mesh) const override;
			const char* getName() const override
			{
				return "GreedyMesher";
			}
		};

		// ============================================================================
		// Mesh Generator System
		// ============================================================================

		class MeshGenerator
		{
		public:
			// Configuration
			struct Config
			{
				bool enableGreedyMeshing = true;
				bool enableAmbientOcclusion = true;
				bool enableSmoothLighting = false;
				int maxVerticesPerBuffer = 65536;

				// LOD settings (for future use)
				float lodDistances[4] = { 32.0f, 64.0f, 128.0f, 256.0f };
			};

		private:
			const VoxelStorage* storage;
			Config config;

			// Meshing strategies
			std::unique_ptr<SimpleMesher> simpleMesher;
			std::unique_ptr<GreedyMesher> greedyMesher;

			// Mesh cache
			std::unordered_map<ChunkPos, std::unique_ptr<ChunkMesh>> meshCache;
			mutable Mutex cacheMutex;

			// Statistics
			struct Stats
			{
				Atomic<size_t> meshesGenerated{ 0 };
				Atomic<size_t> totalTriangles{ 0 };
				Atomic<size_t> totalVertices{ 0 };
				Atomic<double> totalGenerationTime{ 0 };
			} stats;

		public:
			MeshGenerator(const VoxelStorage* storage, const Config& config = Config());
			~MeshGenerator() = default;

			// ========== Mesh Generation ==========

			// Generate or get cached mesh for chunk
			ChunkMesh* getMesh(const ChunkPos& pos);

			// Force regenerate mesh
			void regenerateMesh(const ChunkPos& pos);

			// Generate mesh for multiple chunks (can be parallelized)
			void generateMeshes(const std::vector<ChunkPos>& positions);

			// Mark mesh as dirty
			void invalidateMesh(const ChunkPos& pos);

			// Clear mesh cache
			void clearCache();

			// ========== Configuration ==========

			const Config& getConfig() const
			{
				return config;
			}
			void setConfig(const Config& newConfig)
			{
				config = newConfig;
			}

			// ========== Statistics ==========

			size_t getMeshCount() const
			{
				return meshCache.size();
			}
			size_t getTotalTriangles() const
			{
				return stats.totalTriangles.Load();
			}
			size_t getTotalVertices() const
			{
				return stats.totalVertices.Load();
			}
			double getAverageGenerationTime() const;

			// ========== Ambient Occlusion ==========

			// Calculate ambient occlusion for a vertex
			uint8_t calculateAO(const Chunk* chunk,
								int x, int y, int z,
								FaceDirection face,
								int vertexIndex);

			// Smooth lighting calculation
			uint8_t calculateSmoothLighting(const Chunk* chunk,
											int x, int y, int z,
											FaceDirection face);
		};

		// ============================================================================
		// Mesh Optimization Utilities
		// ============================================================================

		class MeshOptimizer
		{
		public:
			// Optimize mesh indices for vertex cache
			static void optimizeIndices(std::vector<uint32_t>& indices,
										const std::vector<VoxelVertex>& vertices);

			// Remove duplicate vertices
			static void removeDuplicates(std::vector<VoxelVertex>& vertices,
										 std::vector<uint32_t>& indices);

			// simply mesh for LOD
			static void simplifyMesh(std::vector<VoxelVertex>& vertices,
									 std::vector<uint32_t>& indices,
									 float targetReduction);
		};

	} // namespace Rendering

} // namespace VoxelEngine