#pragma once
#include "PackedFaceFormat.h"
#include "FastVoxelStorage.h"
#include <vector>
#include <memory>
#include <bgfx/bgfx.h>
#include <glm/glm.hpp>

/**
 * FastMeshGenerator.h
 * 
 * GREEDY MESHING SYSTEM
 * 
 * Purpose: Convert sorted faces + optimized mesh
 * 
 * Pipeline Position:
 * 1. FastVoxelStorage extracts & sorts faces (~1ms)
 * 2. FastMeshGenerator performs greedy meshing (~1-2ms) <- THIS
 * 3. FastVoxelRenderer uploads mesh -> GPU
 * 
 * Philosophy: "One loop, one pass, straight through data unconditionally"
 * - No scatter/gather operations
 * - No complex buffer pooling
 * - Stateless: faces in -> mesh out
 * - Caching happens at RenderPipeline level, not here
 */

namespace VoxelEngine
{

	namespace FastVoxel
	{

		//=============================================================================
		// MESH VERTEX FORMAT
		//=============================================================================

		/**
		 * GPU-friendly vertex format
		 * 28 bytes per vertex (aligned to 32 bytes by GPU)
		 * 
		 * Packed normal saves space vs. 3 floats
		 * ARGB color matches PackedFace format
		 */
		struct FastVertex
		{
			float x, y, z;           // Position (12 bytes)
			float u, v;              // Texture coordinates (8 bytes)
			uint32_t normal;         // Packed normal (4 bytes)
			uint32_t color;          // ARGB color (4 bytes)

			static bgfx::VertexLayout s_vertexLayout;

			/**
			 * Initialize vertex layout for bgfx
			 * Called once at engine startup
			 */
			static void init()
			{
				s_vertexLayout
					.begin()
					.add(bgfx::Attrib::Position, 3, bgfx::AttribType::Float)
					.add(bgfx::Attrib::TexCoord0, 2, bgfx::AttribType::Float)
					.add(bgfx::Attrib::Normal, 4, bgfx::AttribType::Uint8, true)
					.add(bgfx::Attrib::Color0, 4, bgfx::AttribType::Uint8, true)
					.end();
			}

			/**
			 * Pack normal vector into uint32
			 * Maps [-1,1] -> [0,255] per component
			 */
			static uint32_t packNormal(const glm::vec3& n)
			{
				uint8_t x = static_cast<uint8_t>((n.x * 0.5f + 0.5f) * 255.0f);
				uint8_t y = static_cast<uint8_t>((n.y * 0.5f + 0.5f) * 255.0f);
				uint8_t z = static_cast<uint8_t>((n.z * 0.5f + 0.5f) * 255.0f);
				return (x << 24) | (y << 16) | (z << 8) | 255;
			}
		};

		//=============================================================================
		// MESH CONTAINER
		//=============================================================================

		/**
		 * CPU-side mesh data before GPU upload
		 * 
		 * Contains:
		 * - Vertex array (position, UV, normal, color)
		 * - Index array (32-bit indices for large meshes)
		 * - Bounds for culling
		 * - Statistics for profiling
		 */
		class FastMesh
		{
		private:
			std::vector<FastVertex> vertices;
			std::vector<uint32_t> indices;

			// Statistics
			uint32_t quadCount = 0;
			uint32_t mergedQuads = 0;  // How many were merged by greedy meshing
			AABB bounds;

		public:
			/**
			 * Pre-allocate buffers for known face count
			 * Reduces reallocation during mesh generation
			 * 
			 * Called by: FastMeshGenerator before greedy meshing
			 */
			void reserve(size_t vertexCount, size_t indexCount)
			{
				vertices.reserve(vertexCount);
				indices.reserve(indexCount);
			}

			/**
			 * Add quad from greedy meshing
			 * 
			 * Generates:
			 * - 4 vertices (corners of merged quad)
			 * - 6 indices (2 triangles)
			 * - Updates bounds
			 * 
			 * Called by: FastMeshGenerator::greedyMesh()
			 */
			void addQuad(const GreedyQuad& quad);

			/**
			 * Clear mesh data for reuse
			 */
			void clear()
			{
				vertices.clear();
				indices.clear();
				quadCount = 0;
				mergedQuads = 0;
				bounds = AABB();
			}

			// Accessors
			const std::vector<FastVertex>& getVertices() const { return vertices; }
			const std::vector<uint32_t>& getIndices() const { return indices; }
			std::vector<FastVertex>& getVertices() { return vertices; }
			std::vector<uint32_t>& getIndices() { return indices; }

			const AABB& getBounds() const { return bounds; }
			AABB& getBounds() { return bounds; }

			uint32_t getQuadCount() const { return quadCount; }
			uint32_t getMergedQuads() const { return mergedQuads; }
			uint32_t getVertexCount() const { return static_cast<uint32_t>(vertices.size()); }
			uint32_t getIndexCount() const { return static_cast<uint32_t>(indices.size()); }
			uint32_t getTriangleCount() const { return static_cast<uint32_t>(indices.size()) / 3; }

			/**
			 * Check if mesh is empty
			 */
			bool isEmpty() const { return vertices.empty(); }

			/**
			 * Get memory usage in bytes
			 */
			size_t getMemoryUsage() const
			{
				return vertices.size() * sizeof(FastVertex) +
					indices.size() * sizeof(uint32_t);
			}

			/**
			 * Debug print mesh info
			 */
			void debugPrintGeometry() const;
		};

		//=============================================================================
		// FAST MESH GENERATOR
		//=============================================================================

		/**
		 * Stateless mesh generator
		 * 
		 * Core Operation: Greedy Meshing
		 * - Input: Sorted FaceBatch
		 * - Output: Optimized FastMesh
		 * - Time: ~1-2ms for typical scene
		 * 
		 * Algorithm: O(n) single-pass greedy merge
		 * - Horizontal merge first (extend width)
		 * - Vertical merge second (extend height)
		 * - No scatter/gather, pure sequential access
		 * - Compatibility key enables branchless merging
		 */
		class FastMeshGenerator
		{
		public:
			struct Config
			{
				// Greedy meshing settings
				bool enableGreedyMeshing = true;
				bool enableVerticalMerge = true;  // After horizontal merge
				
				// Performance tuning
				size_t maxVerticesPerMesh = 100000;  // For buffer reservation
				
				// Statistics
				bool enableProfiling = false;
			};

			struct Stats
			{
				Atomic<uint64_t> totalMeshesGenerated{ 0 };
				Atomic<uint64_t> totalQuadsGenerated{ 0 };
				Atomic<uint64_t> totalFacesProcessed{ 0 };

				double averageGenerationTime = 0.0;  // milliseconds
				double lastGenerationTime = 0.0;

				// Greedy meshing efficiency
				double averageCompressionRatio = 0.0;  // quads / original faces
			};

		private:
			Config config;
			Stats stats;
			VoxelMemoryManager* memManager;  // For potential future optimizations

		public:
			FastMeshGenerator(VoxelMemoryManager* manager, const Config& cfg = Config())
				: config(cfg), memManager(manager) {}

			//=========================================================================
			// MESH GENERATION (Primary Operation)
			//=========================================================================
			
			/**
			 * Generate optimized mesh from sorted faces
			 * 
			 * CRITICAL PATH - Called for every visible region
			 * 
			 * Steps:
			 * 1. Verify faces are sorted (debug mode only)
			 * 2. Reserve mesh buffers based on expected size
			 * 3. Run greedy meshing algorithm -> generate quads
			 * 4. Convert quads -> vertices/indices
			 * 5. Calculate mesh bounds
			 * 6. Update statistics
			 * 
			 * Performance Target: ~1-2ms for 100k faces
			 * 
			 * @param faces Sorted FaceBatch from FastVoxelStorage
			 * @return Unique pointer to generated mesh (ownership transferred)
			 * 
			 * Called by: RenderPipeline (async) or FastVoxelRenderer (sync)
			 */
			std::unique_ptr<FastMesh> generateMesh(const FaceBatch& faces);

			//=========================================================================
			// GREEDY MESHING ALGORITHM
			//=========================================================================
			
			/**
			 * Core greedy meshing algorithm
			 * 
			 * ULTRA-FAST O(n) IMPLEMENTATION
			 * 
			 * Requirements:
			 * - Faces MUST be sorted by [axis|band|posY|posX|color]
			 * - Uses compatibility key for branchless merging
			 * - No scatter/gather operations
			 * 
			 * Algorithm:
			 * 1. Create used[] bitmap (tracks merged faces)
			 * 2. For each unused face:
			 *    a. Find max horizontal extent (same Y, adjacent X)
			 *    b. Try extend vertically (same X range, adjacent Y rows)
			 *    c. Mark all merged faces as used
			 *    d. Create GreedyQuad representing merged region
			 * 
			 * Compatibility Key:
			 * - Masks out posX from packed face data
			 * - Gives: [axis|band|posY|color]
			 * - Single comparison checks if faces can merge
			 * 
			 * Performance:
			 * - 100k faces -> ~1-2ms
			 * - Compression ratio: typically 60-80% reduction
			 * - Memory: O(n) for used[] bitmap
			 * 
			 * @param faces Sorted face batch (MUST be sorted!)
			 * @param outQuads Output vector of merged quads
			 * 
			 * Called by: generateMesh()
			 */
			void greedyMesh(const FaceBatch& faces, std::vector<GreedyQuad>& outQuads);

			//=========================================================================
			// STATISTICS & DEBUGGING
			//=========================================================================

			const Stats& getStats() const { return stats; }
			const Config& getConfig() const { return config; }
			void setConfig(const Config& cfg) { config = cfg; }

			/**
			 * Reset statistics
			 */
			void resetStats()
			{
				stats.totalMeshesGenerated.Store(0);
				stats.totalQuadsGenerated.Store(0);
				stats.totalFacesProcessed.Store(0);
				stats.averageGenerationTime = 0.0;
				stats.averageCompressionRatio = 0.0;
			}

			/**
			 * Print performance report
			 */
			void logStats() const;

		private:
			/**
			 * Convert GreedyQuad to mesh vertices
			 * 
			 * Generates 4 vertices based on:
			 * - Quad axis (X/Y/Z face direction)
			 * - Band (position along axis)
			 * - Start position (X, Y)
			 * - Size (width, height)
			 * 
			 * Called by: generateMesh()
			 */
			void quadToVertices(const GreedyQuad& quad, FastMesh& mesh);

			/**
			 * Calculate mesh bounds from vertices
			 */
			AABB calculateBounds(const std::vector<FastVertex>& vertices) const;

			/**
			 * Update running average statistics
			 */
			void updateRunningAverage(double newValue, double& average, uint64_t count);
		};

	} // namespace FastVoxel

} // namespace VoxelEngine