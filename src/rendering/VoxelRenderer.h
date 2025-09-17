#pragma once
#include "EngineMath.h"
#include "MeshGenerator.h"
#include "TextureAtlas.h"
#include "platform/FileSystem.h"
#include <bgfx/bgfx.h>
#include <unordered_map>
#include <vector>
#include <cstdint>
#include <memory>
#include <sstream>

namespace VoxelEngine
{

	namespace Rendering
	{

		// ============================================================================
		// Voxel Renderer using BGFX
		// ============================================================================

		class VoxelRenderer
		{
		public:
			// Render settings
			struct Settings
			{
				bool enableShadows = false;
				bool enableSSAO = false;
				bool enableFog = true;
				float fogStart = 50.0f;
				float fogEnd = 200.0f;
				uint32_t fogColor = 0xFFCCCCCC;
				uint32_t clearColor = 0xFF87CEEB; // Sky blue
			};

			// Debug rendering modes
			enum class DebugRenderMode
			{
				NORMAL,           // Regular textured rendering
				WIREFRAME,        // Wireframe only
				WIREFRAME_ONLY,   // Wireframe without fill
				FLAT_COLOR,       // Single color per chunk
				VERTEX_NORMALS,   // Color-coded normals
				MESH_DENSITY,     // Color-coded triangle density
				BUFFER_TYPES,     // Different colors for opaque/transparent/foliage
				CHUNK_BOUNDS      // Render chunk boundaries
			};

			struct DebugSettings
			{
				DebugRenderMode renderMode = DebugRenderMode::NORMAL;
				bool showWireframe = false;
				bool showChunkBounds = false;
				bool showVertexNormals = false;
				bool forceSimpleShader = false; // Use basic color shader instead of complex voxel shader
				uint32_t wireframeColor = 0xFF00FF00; // Green wireframe
				uint32_t chunkBoundsColor = 0xFFFF0000; // Red chunk bounds
				float wireframeThickness = 1.0f;
			};

			// Debug control methods
			void setDebugRenderMode(DebugRenderMode mode);
			void toggleWireframe();
			void toggleChunkBounds();
			void enableForceSimpleShader(bool enable);

			const DebugSettings& getDebugSettings() const
			{
				return m_debugSettings;
			}

		private:
			// Vertex layout reference for voxel meshes
			const bgfx::VertexLayout& m_vertexLayout;

			// Shader programs
			bgfx::ProgramHandle m_opaqueProgram;
			bgfx::ProgramHandle m_transparentProgram;
			bgfx::ProgramHandle m_foliageProgram;
			bgfx::ProgramHandle m_shadowProgram;

			// Debug shader programs
			bgfx::ProgramHandle m_debugWireframeProgram;
			bgfx::ProgramHandle m_debugFlatColorProgram;
			bgfx::ProgramHandle m_debugNormalsProgram;

			// Uniforms
			bgfx::UniformHandle m_fogParamsUniform;
			bgfx::UniformHandle m_lightDirUniform;
			bgfx::UniformHandle m_timeUniform;

			// Debug uniforms
			bgfx::UniformHandle m_debugColorUniform;

			// Texture atlas
			//bgfx::TextureHandle m_textureAtlas;
			bgfx::UniformHandle m_textureUniform;

			// Debug geometry
			bgfx::VertexBufferHandle m_chunkBoundsVB;
			bgfx::IndexBufferHandle m_chunkBoundsIB;

			// Chunk mesh cache
			struct ChunkRenderData
			{
				// Vertex and index buffers
				bgfx::VertexBufferHandle opaqueVB;
				bgfx::IndexBufferHandle opaqueIB;
				bgfx::VertexBufferHandle transparentVB;
				bgfx::IndexBufferHandle transparentIB;
				bgfx::VertexBufferHandle foliageVB;
				bgfx::IndexBufferHandle foliageIB;

				// Counts
				uint32_t opaqueIndexCount = 0;
				uint32_t transparentIndexCount = 0;
				uint32_t foliageIndexCount = 0;

				// Version for cache invalidation
				uint32_t version = 0;

				// Verification
				bool hasValidBuffers() const;

				// Cleanup
				void destroy();
			};

			std::unordered_map<Core::ChunkPos, ChunkRenderData> m_chunkBuffers;
			Mutex m_chunkMutex;

			// Texture management
			std::unique_ptr<TextureAtlas> m_textureAtlas;
			VoxelTextureManager m_textureManager;

			// File system singleton
			FileSystem& s_fileSystem;

			// View and projection matrices
			glm::mat4 m_viewMatrix;
			glm::mat4 m_projMatrix;
			glm::mat4 m_viewProjMatrix;

			// Render settings
			Settings m_settings;
			DebugSettings m_debugSettings;
			bool m_wireframeMode = false;

			// Window dimensions
			uint32_t m_width = 1920;
			uint32_t m_height = 1080;

			// Performance counters
			struct Stats
			{
				uint32_t drawCalls = 0;
				uint32_t trianglesSubmitted = 0;
				uint32_t chunksRendered = 0;
			} m_stats;

		public:
			VoxelRenderer();
			~VoxelRenderer();

			// ========== Initialization ==========

			bool initialize(void* nativeWindowHandle, uint32_t width, uint32_t height);
			void shutdown();

			// ========== Frame Management ==========

			void beginFrame();
			void endFrame();

			// ========== Matrix Setup ==========

			void setViewMatrix(const glm::mat4& view);
			void setProjectionMatrix(const glm::mat4& proj);
			void setViewProjectionMatrix(const glm::mat4& viewProj);

			// ========== Chunk Rendering ==========

			// Upload mesh data to GPU buffers
			void uploadChunkMesh(const Core::ChunkPos& pos, const ChunkMesh* mesh);

			// Render a chunk mesh
			void renderChunkMesh(const ChunkMesh* mesh, int lodLevel = 0);

			// Render chunk at position
			void renderChunk(const Core::ChunkPos& pos, int lodLevel = 0);

			// Batch render multiple chunks
			void renderChunks(const std::vector<Core::ChunkPos>& chunks);

			// ========== Settings ==========

			const Settings& getSettings() const
			{
				return m_settings;
			}
			void setSettings(const Settings& settings)
			{
				m_settings = settings;
			}

			void setWireframeMode(bool enabled)
			{
				m_wireframeMode = enabled;
			}
			bool isWireframeMode() const
			{
				return m_wireframeMode;
			}

			void setClearColor(uint32_t color)
			{
				m_settings.clearColor = color;
			}

			// ========== Window Management ==========

			void resize(uint32_t width, uint32_t height);

			// ========== Statistics ==========

			const Stats& getStats() const
			{
				return m_stats;
			}
			void resetStats()
			{
				m_stats = {};
			}

			// ========== Debug Rendering ==========

			void drawDebugBox(const glm::vec3& min, const glm::vec3& max, uint32_t color = 0xFF00FF00);
			void drawDebugLine(const glm::vec3& start, const glm::vec3& end, uint32_t color = 0xFFFFFFFF);
			void drawDebugSphere(const glm::vec3& center, float radius, uint32_t color = 0xFF0000FF);

		private:
			// Load shaders from embedded data or files
			bool loadShaders();

			// Create texture atlas
			bool createTextureAtlas();

			// Convert mesh to GPU buffers
			ChunkRenderData createRenderDataSafe(const ChunkMesh* mesh);
			void destroyRenderDataSafe(ChunkRenderData& data);

			// Submit draw call for chunk
			void submitChunk(const ChunkRenderData& data, const Core::ChunkPos& pos, int lodLevel);

			// Debug system methods
			bool initializeDebugSystem();
			bool loadDebugShaders();
			void createDebugGeometry();

			// Debug rendering methods
			void submitChunkNormal(const ChunkRenderData& data, const float* modelMatrix, const ChunkPos& pos);
			void submitChunkWireframe(const ChunkRenderData& data, const float* modelMatrix, const ChunkPos& pos);
			void submitChunkFlatColor(const ChunkRenderData& data, const float* modelMatrix, const ChunkPos& pos);
			void submitChunkBufferTypes(const ChunkRenderData& data, const float* modelMatrix, const ChunkPos& pos);
			void renderChunkBounds(const ChunkPos& pos, const float* modelMatrix);
		};

	} // namespace Rendering

} // namespace VoxelEngine