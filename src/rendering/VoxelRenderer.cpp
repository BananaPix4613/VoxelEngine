#include "VoxelRenderer.h"
#include "Shader.h"
#include <iostream>
#include <chrono>
#include <algorithm>
#include <bgfx/platform.h>
#include <bx/math.h>

#ifdef VOXEL_PLATFORM_WINDOWS
#include <Windows.h>
#endif

#define BGFX_CAPS_VERTEX_ATTRIB_UINT10

namespace VoxelEngine
{

	namespace Rendering
	{

		using namespace Core;

		// ============================================================================
		// ChunkRenderData Implementation
		// ============================================================================

		bool VoxelRenderer::ChunkRenderData::hasValidBuffers() const
		{
			return bgfx::isValid(opaqueVB) || bgfx::isValid(transparentVB) || bgfx::isValid(foliageVB);
		}

		void VoxelRenderer::ChunkRenderData::destroy()
		{
			opaqueVB = BGFX_INVALID_HANDLE;
			opaqueIB = BGFX_INVALID_HANDLE;
			transparentVB = BGFX_INVALID_HANDLE;
			transparentIB = BGFX_INVALID_HANDLE;
			foliageVB = BGFX_INVALID_HANDLE;
			foliageIB = BGFX_INVALID_HANDLE;

			opaqueIndexCount = 0;
			transparentIndexCount = 0;
			foliageIndexCount = 0;
			version = 0;
		}

		// ============================================================================
		// VoxelRenderer Implementation
		// ============================================================================

		VoxelRenderer::VoxelRenderer()
			: m_opaqueProgram(BGFX_INVALID_HANDLE)
			, m_transparentProgram(BGFX_INVALID_HANDLE)
			, m_foliageProgram(BGFX_INVALID_HANDLE)
			, m_shadowProgram(BGFX_INVALID_HANDLE)
			, m_lightDirUniform(BGFX_INVALID_HANDLE)
			, m_ambientColorUniform(BGFX_INVALID_HANDLE)
			, m_fogParamsUniform(BGFX_INVALID_HANDLE)
			, m_timeUniform(BGFX_INVALID_HANDLE)
			, m_textureUniform(BGFX_INVALID_HANDLE)
			, m_debugWireframeProgram(BGFX_INVALID_HANDLE)
			, m_debugFlatColorProgram(BGFX_INVALID_HANDLE)
			, m_debugNormalsProgram(BGFX_INVALID_HANDLE)
			, m_debugColorUniform(BGFX_INVALID_HANDLE)
			, m_chunkBoundsVB(BGFX_INVALID_HANDLE)
			, m_chunkBoundsIB(BGFX_INVALID_HANDLE)
			, s_fileSystem(FileSystem::Get())
			, s_textureManager(VoxelTextureManager::Get()) {}

		VoxelRenderer::~VoxelRenderer()
		{
			shutdown();
		}

		bool VoxelRenderer::initialize(void* nativeWindowHandle, uint32_t width, uint32_t height)
		{
			m_width = width;
			m_height = height;
			m_resetFlags = BGFX_RESET_VSYNC;

			std::cout << "Initializing VoxelRenderer..." << std::endl;
			std::cout << "Window handle: " << nativeWindowHandle << std::endl;
			std::cout << "Window size: " << width << "x" << height << std::endl;

			// Validate window handle
			if (!nativeWindowHandle)
			{
				std::cerr << "ERROR: Invalid window handle provided to VoxelRenderer!" << std::endl;
				return false;
			}

#ifdef VOXEL_PLATFORM_WINDOWS
			HWND hwnd = (HWND)nativeWindowHandle;
			if (!IsWindow(hwnd))
			{
				std::cerr << "ERROR: Invalid HWND provided to VoxelRenderer!" << std::endl;
				return false;
			}
			std::cout << "HWND validation passed" << std::endl;
#endif

			// Signal to bgfx not to create a render thread
			bgfx::renderFrame();

			// Setup platform data
			bgfx::PlatformData pd;
			memset(&pd, 0, sizeof(pd));
			pd.nwh = nativeWindowHandle;
			pd.context = nullptr;
			pd.backBuffer = nullptr;
			pd.backBufferDS = nullptr;

			// Platform-specific display handle (only needed for X11)
#ifdef VOXEL_PLATFORM_LINUX
			// For X11, we might need the display handle
			// This should ideally come from the Window class
			pd.ndt = nullptr; // Window should provide this if needed
#endif

			bgfx::setPlatformData(pd);

			// Try different renderers in order of preference
			std::vector<bgfx::RendererType::Enum> renderers = {
				bgfx::RendererType::Direct3D11,
				bgfx::RendererType::OpenGL,
				bgfx::RendererType::Direct3D12,
				bgfx::RendererType::Vulkan
			};

			for (auto rendererType : renderers)
			{
				std::cout << "Trying renderer: " << bgfx::getRendererName(rendererType) << std::endl;

				bgfx::Init init;
				init.type = rendererType;
				init.vendorId = BGFX_PCI_ID_NONE;
				init.resolution.width = width;
				init.resolution.height = height;
				init.resolution.reset = m_resetFlags;
				init.platformData = pd;

				// Set reasonable limits
				init.limits.maxEncoders = 4; // Support for multi-threading
				init.limits.transientVbSize = 16 << 20; // 16MB for voxel geometry
				init.limits.transientIbSize = 8 << 20;  // 8MB for indices

				if (bgfx::init(init))
				{
					std::cout << "Successfully initialized bgfx with: "
						<< bgfx::getRendererName(bgfx::getRendererType()) << std::endl;
					break;
				}
				else
				{
					std::cout << "Failed to initialize with " << bgfx::getRendererName(rendererType) << std::endl;
					bgfx::shutdown();
				}

				if (rendererType == renderers.back())
				{
					std::cerr << "All renderers failed to initialize!" << std::endl;
					return false;
				}
			}

			// Verify bgfx initialized properly
			if (bgfx::getRendererType() == bgfx::RendererType::Noop)
			{
				std::cerr << "bgfx initialized but using NOOP renderer!" << std::endl;
				return false;
			}

			// Enable debug features
			bgfx::setDebug(BGFX_DEBUG_TEXT | BGFX_DEBUG_STATS);

			// Initialize voxel vertex layout
			VoxelVertex::init();

			// Set initial view
			bgfx::setViewClear(0,
							   BGFX_CLEAR_COLOR | BGFX_CLEAR_DEPTH,
							   m_settings.clearColor,
							   1.0f,
							   0);

			bgfx::setViewRect(0, 0, 0, static_cast<uint16_t>(width), static_cast<uint16_t>(height));

			// Create custom uniforms
			m_lightDirUniform = bgfx::createUniform("u_lightDir", bgfx::UniformType::Vec4);
			m_ambientColorUniform = bgfx::createUniform("u_ambientColor", bgfx::UniformType::Vec4);
			m_fogParamsUniform = bgfx::createUniform("u_fogParams", bgfx::UniformType::Vec4);
			m_timeUniform = bgfx::createUniform("u_time", bgfx::UniformType::Vec4);
			m_textureUniform = bgfx::createUniform("u_texColor", bgfx::UniformType::Sampler);

			if (!loadShaders())
			{
				std::cerr << "Failed to load shaders!" << std::endl;
				return false;
			}

			// Initialize texture manager
			// Should populate default textures procedurally for now
			if (!s_textureManager.Initialize())
			{
				std::cerr << "Failed to initialize texture manager!" << std::endl;
				return false;
			}

			// Validate and debug
			s_textureManager.validateAllVoxelTextures();
			s_textureManager.printAtlasInfo();

			// Initialize debug system after main initialization
			if (!initializeDebugSystem())
			{
				std::cerr << "Warning: Debug system initialization failed" << std::endl;
				// Don't fail main initialization for debug system
			}

			std::cout << "VoxelRenderer initialized successfully" << std::endl;
			return true;
		}

		void VoxelRenderer::shutdown()
		{
			bgfx::frame(); // Submit an empty frame
			bgfx::frame(); // Double buffer

			// Clear chunk buffer cache
			for (auto& pair : m_chunkBuffers)
			{
				pair.second.destroy();
			}
			m_chunkBuffers.clear();

			// Destroy shaders
			if (bgfx::isValid(m_opaqueProgram)) bgfx::destroy(m_opaqueProgram);
			if (bgfx::isValid(m_transparentProgram)) bgfx::destroy(m_transparentProgram);
			if (bgfx::isValid(m_foliageProgram)) bgfx::destroy(m_foliageProgram);
			if (bgfx::isValid(m_shadowProgram)) bgfx::destroy(m_shadowProgram);

			// Destroy uniforms
			if (bgfx::isValid(m_lightDirUniform)) bgfx::destroy(m_lightDirUniform);
			if (bgfx::isValid(m_ambientColorUniform)) bgfx::destroy(m_ambientColorUniform);
			if (bgfx::isValid(m_fogParamsUniform)) bgfx::destroy(m_fogParamsUniform);
			if (bgfx::isValid(m_timeUniform)) bgfx::destroy(m_timeUniform);
			if (bgfx::isValid(m_textureUniform)) bgfx::destroy(m_textureUniform);

			// Clean up debug resources
			if (bgfx::isValid(m_debugWireframeProgram)) bgfx::destroy(m_debugWireframeProgram);
			if (bgfx::isValid(m_debugFlatColorProgram)) bgfx::destroy(m_debugFlatColorProgram);
			if (bgfx::isValid(m_debugNormalsProgram)) bgfx::destroy(m_debugNormalsProgram);
			if (bgfx::isValid(m_debugColorUniform)) bgfx::destroy(m_debugColorUniform);
			if (bgfx::isValid(m_chunkBoundsVB)) bgfx::destroy(m_chunkBoundsVB);
			if (bgfx::isValid(m_chunkBoundsIB)) bgfx::destroy(m_chunkBoundsIB);

			bgfx::shutdown();
		}

		void VoxelRenderer::beginFrame()
		{
			// Reset stats
			m_stats.drawCalls = 0;
			m_stats.trianglesSubmitted = 0;
			m_stats.chunksRendered = 0;

			// Touch view to ensure it's cleared
			bgfx::touch(0);

			// Set directional light (optimized for isometric view)
			float lightDir[4] = {
				0.5f,   // X: from right
				-0.7f,  // Y: from above
				-0.5f,  // Z: from back
				0.8f    // Intensity
			};
			bgfx::setUniform(m_lightDirUniform, lightDir);

			// Ambient lighting
			const float ambientColor[4] = {
				0.35f,  // R
				0.38f,  // G
				0.45f,  // B
				1.8f    // Intensity
			};
			bgfx::setUniform(m_ambientColorUniform, ambientColor);

			// Set fog parameters
			float fogParams[4] = {
				m_settings.fogStart,
				m_settings.fogEnd,
				m_settings.enableFog ? 1.0f : 0.0f,
				0.0f
			};
			bgfx::setUniform(m_fogParamsUniform, fogParams);

			// Update time uniform for animations
			static auto startTime = std::chrono::steady_clock::now();
			auto currentTime = std::chrono::steady_clock::now();
			auto duration = currentTime - startTime;
			float time = std::chrono::duration<float>(duration).count();

			float timeData[4] = { time, std::sin(time), std::cos(time), 0.0f };
			bgfx::setUniform(m_timeUniform, timeData);
		}

		void VoxelRenderer::endFrame()
		{
			// Submit frame
			bgfx::frame();
		}

		void VoxelRenderer::setViewMatrix(const glm::mat4& view)
		{
			m_viewMatrix = view;
			m_viewProjMatrix = m_projMatrix * m_viewMatrix;
		}

		void VoxelRenderer::setProjectionMatrix(const glm::mat4& proj)
		{
			m_projMatrix = proj;
			m_viewProjMatrix = m_projMatrix * m_viewMatrix;
		}

		void VoxelRenderer::setViewProjectionMatrix(const glm::mat4& view, const glm::mat4& proj)
		{
			m_viewProjMatrix = proj * view;
			m_viewMatrix = view;
			m_projMatrix = proj;
			const float* viewPtr = glm::value_ptr(view);
			const float* projPtr = glm::value_ptr(proj);
			bgfx::setViewTransform(0, viewPtr, projPtr);
		}

		void VoxelRenderer::uploadChunkMesh(const ChunkPos& pos, const ChunkMesh* mesh)
		{
			if (!mesh)
			{
				std::cerr << "ERROR: uploadChunkMesh called with null mesh!" << std::endl;
				return;
			}

			// Thread-safe access to chunk buffers
			LockGuard lock(m_chunkMutex);

			//std::cout << "Uploading mesh for chunk (" << pos.x << ", " << pos.y << ", " << pos.z << ")" << std::endl;

			// Check if mesh has any geometry
			const auto& opaqueMesh = mesh->getOpaqueMesh();
			const auto& transparentMesh = mesh->getTransparentMesh();
			const auto& foliageMesh = mesh->getFoliageMesh();

			bool hasGeometry = !opaqueMesh.empty() || !transparentMesh.empty() || !foliageMesh.empty();
			if (!hasGeometry)
			{
				std::cout << "Mesh has no geometry, skipping upload" << std::endl;
				return;
			}

			// Find existing render data (if any)
			auto it = m_chunkBuffers.find(pos);
			if (it != m_chunkBuffers.end())
			{
				// Safely destroy existing buffers before creating new ones
				std::cout << "Destroying existing buffers for chunk" << std::endl;
				destroyRenderDataSafe(it->second);
			}

			// Create new render data
			//std::cout << "Creating new render data..." << std::endl;
			ChunkRenderData newRenderData = createRenderDataSafe(mesh);

			// Only store if creation was successful
			if (newRenderData.hasValidBuffers())
			{
				m_chunkBuffers[pos] = std::move(newRenderData);
				//std::cout << "Successfully uploaded mesh for chunk (" << pos.x << ", " << pos.y << ", " << pos.z << ")" << std::endl;
			}
			else
			{
				std::cerr << "ERROR: Failed to create render buffers for chunk (" << pos.pos.x << ", " << pos.pos.y << ", " << pos.pos.z << ")" << std::endl;
			}
		}

		void VoxelRenderer::destroyRenderDataSafe(ChunkRenderData& data)
		{
			// Only destroy valid handles
			if (bgfx::isValid(data.opaqueVB))
			{
				std::cout << "    Destroying opaque VB" << std::endl;
				bgfx::destroy(data.opaqueVB);
				data.opaqueVB = BGFX_INVALID_HANDLE;
			}

			if (bgfx::isValid(data.opaqueIB))
			{
				std::cout << "    Destroying opaque IB" << std::endl;
				bgfx::destroy(data.opaqueIB);
				data.opaqueIB = BGFX_INVALID_HANDLE;
			}

			if (bgfx::isValid(data.transparentVB))
			{
				std::cout << "    Destroying transparent VB" << std::endl;
				bgfx::destroy(data.transparentVB);
				data.transparentVB = BGFX_INVALID_HANDLE;
			}

			if (bgfx::isValid(data.transparentIB))
			{
				std::cout << "    Destroying transparent IB" << std::endl;
				bgfx::destroy(data.transparentIB);
				data.transparentIB = BGFX_INVALID_HANDLE;
			}

			if (bgfx::isValid(data.foliageVB))
			{
				std::cout << "    Destroying foliage VB" << std::endl;
				bgfx::destroy(data.foliageVB);
				data.foliageVB = BGFX_INVALID_HANDLE;
			}

			if (bgfx::isValid(data.foliageIB))
			{
				std::cout << "    Destroying foliage IB" << std::endl;
				bgfx::destroy(data.foliageIB);
				data.foliageIB = BGFX_INVALID_HANDLE;
			}

			// Reset counts
			data.opaqueIndexCount = 0;
			data.transparentIndexCount = 0;
			data.foliageIndexCount = 0;
			data.version = 0;
		}

		void VoxelRenderer::renderChunkMesh(const ChunkMesh* mesh, int lodLevel)
		{
			if (!mesh) return;

			const ChunkPos& pos = mesh->getPosition();

			// Check if chunk has render data
			LockGuard lock(m_chunkMutex);
			auto it = m_chunkBuffers.find(pos);
			if (it == m_chunkBuffers.end())
			{
				return; // No render data available
			}

			submitChunk(it->second, pos, lodLevel);
		}

		void VoxelRenderer::renderChunk(const ChunkPos& pos, int lodLevel)
		{
			LockGuard lock(m_chunkMutex);
			auto it = m_chunkBuffers.find(pos);
			if (it == m_chunkBuffers.end())
			{
				return; // No render data for this chunk
			}

			submitChunk(it->second, pos, lodLevel);
		}

		void VoxelRenderer::renderChunks(const std::vector<ChunkPos>& chunks)
		{
			for (const ChunkPos& pos : chunks)
			{
				renderChunk(pos, 0);
			}
		}

		void VoxelRenderer::resize(uint32_t width, uint32_t height)
		{
			m_width = width;
			m_height = height;

			bgfx::reset(width, height, m_resetFlags);
			bgfx::setViewRect(0, 0, 0, static_cast<uint16_t>(width), static_cast<uint16_t>(height));
		}

		bool VoxelRenderer::loadShaders()
		{
			ShaderManager* shaderMgr = ShaderManager::Get();
			if (!shaderMgr)
			{
				std::cerr << "Failed to get ShaderManager instance!" << std::endl;
				return false;
			}

			// Detect current renderer type and map to directory name
			std::string rendererDir;
			bgfx::RendererType::Enum rendererType = bgfx::getRendererType();

			switch (rendererType)
			{
				case bgfx::RendererType::Direct3D11:
					rendererDir = "dx11";
					break;
				case bgfx::RendererType::Direct3D12:
					rendererDir = "dx12";
					break;
				case bgfx::RendererType::OpenGL:
				case bgfx::RendererType::OpenGLES:
					rendererDir = "glsl";
					break;
				case bgfx::RendererType::Vulkan:
					rendererDir = "spirv";
					break;
				case bgfx::RendererType::Metal:
					rendererDir = "metal";
					break;
				default:
					std::cerr << "ERROR: Unsupported renderer type: "
						<< bgfx::getRendererName(rendererType) << std::endl;
					return false;
			}

			std::cout << "Loading voxel shaders for renderer: "
				<< bgfx::getRendererName(rendererType)
				<< " (directory: " << rendererDir << ")" << std::endl;

			// Build shader paths using FileSystem path utilities
			std::string shaderBaseDir = s_fileSystem.JoinPaths("shaders", "compiled");
			std::string rendererShaderDir = s_fileSystem.JoinPaths(shaderBaseDir, rendererDir);

			// Normalize paths for consistent handling
			rendererShaderDir = s_fileSystem.NormalizePath(rendererShaderDir);

			std::string vsPath = s_fileSystem.JoinPaths(rendererShaderDir, "vs_voxel.bin");
			std::string s_fileSystemOpaquePath = s_fileSystem.JoinPaths(rendererShaderDir, "fs_voxel_opaque.bin");
			std::string s_fileSystemTransparentPath = s_fileSystem.JoinPaths(rendererShaderDir, "fs_voxel_transparent.bin");
			std::string s_fileSystemFoliagePath = s_fileSystem.JoinPaths(rendererShaderDir, "fs_voxel_foliage.bin");

			// Check if shader directory exists
			if (!s_fileSystem.DirectoryExists(rendererShaderDir))
			{
				std::cerr << "ERROR: Shader directory does not exist: " << rendererShaderDir << std::endl;
				std::cerr << "Please compile shaders for " << bgfx::getRendererName(rendererType) << std::endl;

				// List available shader directories for debugging
				std::string compiledDir = s_fileSystem.JoinPaths("shaders", "compiled");
				if (s_fileSystem.DirectoryExists(compiledDir))
				{
					auto availableDirs = s_fileSystem.ListDirectories(compiledDir);
					std::cerr << "Available shader directories:" << std::endl;
					for (const auto& dir : availableDirs)
					{
						std::cerr << "  " << dir << std::endl;
					}
				}

				return false;
			}

			// Check if all required shader files exist
			std::cout << "Checking shader file existence:" << std::endl;

			struct ShaderFile
			{
				std::string path;
				std::string name;
				bool required;
			};

			std::vector<ShaderFile> shaderFiles = {
				{ vsPath, "Vertex Shader", true },
				{ s_fileSystemOpaquePath, "Opaque Fragment Shader", true },
				{ s_fileSystemTransparentPath, "Transparent Fragment Shader", true },
				{ s_fileSystemFoliagePath, "Foliage Fragment Shader", true }
			};

			bool allFilesExist = true;
			for (const auto& shader : shaderFiles)
			{
				bool exists = s_fileSystem.FileExists(shader.path);
				std::cout << "  " << shader.name << ": " << shader.path
					<< " [" << (exists ? "EXISTS" : "MISSING") << "]" << std::endl;

				if (!exists && shader.required)
				{
					allFilesExist = false;
					std::cerr << "ERROR: Required shader file missing: " << shader.path << std::endl;
				}

				// Also check file size to catch empty files
				if (exists)
				{
					size_t fileSize = s_fileSystem.GetFileSize(shader.path);
					std::cout << "    Size: " << fileSize << " bytes" << std::endl;

					if (fileSize == 0)
					{
						std::cerr << "ERROR: Shader file is empty: " << shader.path << std::endl;
						allFilesExist = false;
					}
				}
			}

			if (!allFilesExist)
			{
				std::cerr << "ERROR: Not all required shader files are available!" << std::endl;
				return false;
			}

			// Convert virtual paths to absolute paths for ShaderManager
			std::string absoluteVS = s_fileSystem.GetAbsolutePath(vsPath);
			std::string absolutes_fileSystemOpaque = s_fileSystem.GetAbsolutePath(s_fileSystemOpaquePath);
			std::string absolutes_fileSystemTransparent = s_fileSystem.GetAbsolutePath(s_fileSystemTransparentPath);
			std::string absolutes_fileSystemFoliage = s_fileSystem.GetAbsolutePath(s_fileSystemFoliagePath);

			std::cout << "Loading shaders with absolute paths:" << std::endl;
			std::cout << "  VS: " << absoluteVS << std::endl;
			std::cout << "  FS Opaque: " << absolutes_fileSystemOpaque << std::endl;
			std::cout << "  FS Transparent: " << absolutes_fileSystemTransparent << std::endl;
			std::cout << "  FS Foliage: " << absolutes_fileSystemFoliage << std::endl;

			// Load voxel shaders with detailed error reporting
			std::cout << "Loading opaque shader..." << std::endl;
			Shader* opaqueShader = shaderMgr->loadShader("voxel_opaque", vsPath, absolutes_fileSystemOpaque);
			if (!opaqueShader)
			{
				std::cerr << "ERROR: Failed to load opaque voxel shader!" << std::endl;
				std::cerr << "  Vertex shader: " << vsPath << std::endl;
				std::cerr << "  Fragment shader: " << s_fileSystemOpaquePath << std::endl;
				return false;
			}

			std::cout << "Loading transparent shader..." << std::endl;
			Shader* transparentShader = shaderMgr->loadShader("voxel_transparent", vsPath, absolutes_fileSystemTransparent);
			if (!transparentShader)
			{
				std::cerr << "ERROR: Failed to load transparent voxel shader!" << std::endl;
				return false;
			}

			std::cout << "Loading foliage shader..." << std::endl;
			Shader* foliageShader = shaderMgr->loadShader("voxel_foliage", vsPath, s_fileSystemFoliagePath);
			if (!foliageShader)
			{
				std::cerr << "ERROR: Failed to load foliage voxel shader!" << std::endl;
				return false;
			}

			// Verify shaders are valid
			if (!opaqueShader->isValid())
			{
				std::cerr << "ERROR: Opaque shader failed validation!" << std::endl;
				std::cerr << "  This could indicate shader compilation errors or incompatible shader format" << std::endl;
				return false;
			}
			if (!transparentShader->isValid())
			{
				std::cerr << "ERROR: Transparent shader failed validation!" << std::endl;
				return false;
			}
			if (!foliageShader->isValid())
			{
				std::cerr << "ERROR: Foliage shader failed validation!" << std::endl;
				return false;
			}

			// Store shader program handles
			m_opaqueProgram = opaqueShader->getHandle();
			m_transparentProgram = transparentShader->getHandle();
			m_foliageProgram = foliageShader->getHandle();

			// Verify BGFX handles are valid
			if (!bgfx::isValid(m_opaqueProgram))
			{
				std::cerr << "ERROR: Opaque program handle is invalid!" << std::endl;
				return false;
			}
			if (!bgfx::isValid(m_transparentProgram))
			{
				std::cerr << "ERROR: Transparent program handle is invalid!" << std::endl;
				return false;
			}
			if (!bgfx::isValid(m_foliageProgram))
			{
				std::cerr << "ERROR: Foliage program handle is invalid!" << std::endl;
				return false;
			}

			std::cout << "SUCCESS: All voxel shaders loaded and validated for "
				<< bgfx::getRendererName(rendererType) << std::endl;

			return true;
		}

		VoxelRenderer::ChunkRenderData VoxelRenderer::createRenderDataSafe(const ChunkMesh* mesh)
		{
			ChunkRenderData renderData;

			if (!mesh)
			{
				std::cerr << "ERROR: Null mesh passed to createRenderDataSafe!" << std::endl;
				return renderData;
			}

			try
			{
				// Create opaque mesh buffers
				const auto& opaqueMesh = mesh->getOpaqueMesh();
				if (!opaqueMesh.empty() && !opaqueMesh.vertices.empty() && !opaqueMesh.indices.empty())
				{
					//std::cout << "  Creating opaque buffers: " << opaqueMesh.vertices.size() << " vertices, "
					//	<< opaqueMesh.indices.size() << " indices" << std::endl;

					// Create vertex buffer
					const bgfx::Memory* vbMem = bgfx::makeRef(opaqueMesh.vertices.data(),
															  opaqueMesh.vertices.size() * sizeof(VoxelVertex));
					if (vbMem)
					{
						memcpy(vbMem->data, opaqueMesh.vertices.data(), vbMem->size);
						renderData.opaqueVB = bgfx::createVertexBuffer(vbMem, VoxelVertex::s_vertexLayout);

						if (!bgfx::isValid(renderData.opaqueVB))
						{
							std::cerr << "ERROR: Failed to create opaque vertex buffer!" << std::endl;
							return renderData; // Return early with invalid data
						}
					}

					// Create index buffer
					const bgfx::Memory* ibMem = bgfx::makeRef(opaqueMesh.indices.data(),
															  opaqueMesh.indices.size() * sizeof(uint32_t));
					if (ibMem)
					{
						memcpy(ibMem->data, opaqueMesh.indices.data(), ibMem->size);
						renderData.opaqueIB = bgfx::createIndexBuffer(ibMem);

						if (!bgfx::isValid(renderData.opaqueIB))
						{
							std::cerr << "ERROR: Failed to create opaque index buffer!" << std::endl;
							// Clean up vertex buffer if index buffer fails
							if (bgfx::isValid(renderData.opaqueVB))
							{
								bgfx::destroy(renderData.opaqueVB);
								renderData.opaqueVB = BGFX_INVALID_HANDLE;
							}
							return renderData;
						}

						renderData.opaqueIndexCount = static_cast<uint32_t>(opaqueMesh.indices.size());
						//std::cout << "  Opaque buffers created successfully" << std::endl;
					}
				}
				else
				{
					renderData.opaqueVB = BGFX_INVALID_HANDLE;
					renderData.opaqueIB = BGFX_INVALID_HANDLE;
				}

				// Create transparent mesh buffers  
				const auto& transparentMesh = mesh->getTransparentMesh();
				if (!transparentMesh.empty() && !transparentMesh.vertices.empty() && !transparentMesh.indices.empty())
				{
					//std::cout << "  Creating transparent buffers: " << transparentMesh.vertices.size() << " vertices" << std::endl;

					const bgfx::Memory* vbMem = bgfx::makeRef(transparentMesh.vertices.data(),
															  transparentMesh.vertices.size() * sizeof(VoxelVertex));
					if (vbMem)
					{
						memcpy(vbMem->data, transparentMesh.vertices.data(), vbMem->size);
						renderData.transparentVB = bgfx::createVertexBuffer(vbMem, VoxelVertex::s_vertexLayout);

						if (bgfx::isValid(renderData.transparentVB))
						{
							const bgfx::Memory* ibMem = bgfx::makeRef(transparentMesh.indices.data(),
																	  transparentMesh.indices.size() * sizeof(uint32_t));
							if (ibMem)
							{
								memcpy(ibMem->data, transparentMesh.indices.data(), ibMem->size);
								renderData.transparentIB = bgfx::createIndexBuffer(ibMem);

								if (bgfx::isValid(renderData.transparentIB))
								{
									renderData.transparentIndexCount = static_cast<uint32_t>(transparentMesh.indices.size());
									//std::cout << "  Transparent buffers created successfully" << std::endl;
								}
								else
								{
									std::cerr << "WARNING: Failed to create transparent index buffer" << std::endl;
									bgfx::destroy(renderData.transparentVB);
									renderData.transparentVB = BGFX_INVALID_HANDLE;
								}
							}
						}
						else
						{
							std::cerr << "WARNING: Failed to create transparent vertex buffer" << std::endl;
						}
					}
				}
				else
				{
					renderData.transparentVB = BGFX_INVALID_HANDLE;
					renderData.transparentIB = BGFX_INVALID_HANDLE;
				}

				// Create foliage mesh buffers
				const auto& foliageMesh = mesh->getFoliageMesh();
				if (!foliageMesh.empty() && !foliageMesh.vertices.empty() && !foliageMesh.indices.empty())
				{
					//std::cout << "  Creating foliage buffers: " << foliageMesh.vertices.size() << " vertices" << std::endl;

					const bgfx::Memory* vbMem = bgfx::makeRef(foliageMesh.vertices.data(),
															  foliageMesh.vertices.size() * sizeof(VoxelVertex));
					if (vbMem)
					{
						memcpy(vbMem->data, foliageMesh.vertices.data(), vbMem->size);
						renderData.foliageVB = bgfx::createVertexBuffer(vbMem, VoxelVertex::s_vertexLayout);

						if (bgfx::isValid(renderData.foliageVB))
						{
							const bgfx::Memory* ibMem = bgfx::makeRef(foliageMesh.indices.data(),
																	  foliageMesh.indices.size() * sizeof(uint32_t));
							if (ibMem)
							{
								memcpy(ibMem->data, foliageMesh.indices.data(), ibMem->size);
								renderData.foliageIB = bgfx::createIndexBuffer(ibMem);

								if (bgfx::isValid(renderData.foliageIB))
								{
									renderData.foliageIndexCount = static_cast<uint32_t>(foliageMesh.indices.size());
									//std::cout << "  Foliage buffers created successfully" << std::endl;
								}
								else
								{
									std::cerr << "WARNING: Failed to create foliage index buffer" << std::endl;
									bgfx::destroy(renderData.foliageVB);
									renderData.foliageVB = BGFX_INVALID_HANDLE;
								}
							}
						}
						else
						{
							std::cerr << "WARNING: Failed to create foliage vertex buffer" << std::endl;
						}
					}
				}
				else
				{
					renderData.foliageVB = BGFX_INVALID_HANDLE;
					renderData.foliageIB = BGFX_INVALID_HANDLE;
				}

				// Set version to current mesh version
				renderData.version = mesh->getVersion();
			}
			catch (const std::exception& e)
			{
				std::cerr << "EXCEPTION in createRenderDataSafe: " << e.what() << std::endl;
				destroyRenderDataSafe(renderData); // Clean up partial data
			}

			return renderData;
		}

		void VoxelRenderer::submitChunk(const ChunkRenderData& data, const ChunkPos& pos, int lodLevel)
		{
			static bool debugLogged = false;
			if (!debugLogged)
			{
				//std::cout << "submitChunk called for chunk at (" << pos.x << ", " << pos.y << ", " << pos.z << ")" << std::endl;
				debugLogged = true;
			}

			// Set model matrix for chunk position
			float modelMatrix[16];
			bx::mtxTranslate(modelMatrix,
				pos.pos.x * CHUNK_SIZE,
				pos.pos.y * CHUNK_SIZE,
				pos.pos.z * CHUNK_SIZE
			);

			// Set texture using texture manager atlas
			if (s_textureManager.isInitialized() && bgfx::isValid(m_textureUniform))
			{
				bgfx::setTexture(0, m_textureUniform, s_textureManager.getTextureHandle());
			}

			// Render based on debug mode
			switch (m_debugSettings.renderMode)
			{
				case DebugRenderMode::WIREFRAME_ONLY:
					submitChunkWireframe(data, modelMatrix, pos);
					break;

				case DebugRenderMode::FLAT_COLOR:
					submitChunkFlatColor(data, modelMatrix, pos);
					break;

				/*case DebugRenderMode::VERTEX_NORMALS:
					submitChunkNormals(data, glm::value_ptr(modelMatrix), pos);
					break;*/

				case DebugRenderMode::BUFFER_TYPES:
					submitChunkBufferTypes(data, modelMatrix, pos);
					break;

				default:
					// Normal rendering with optional wireframe overlay
					submitChunkNormal(data, modelMatrix, pos);

					if (m_debugSettings.showWireframe)
					{
						submitChunkWireframe(data, modelMatrix, pos);
					}
					break;
			}

			// Always render chunk bounds if enabled
			if (m_debugSettings.showChunkBounds)
			{
				renderChunkBounds(pos, modelMatrix);
			}

			m_stats.chunksRendered++;
		}

		bool VoxelRenderer::initializeDebugSystem()
		{
			std::cout << "Initializing debug rendering system..." << std::endl;

			// Create debug uniforms
			m_debugColorUniform = bgfx::createUniform("u_debugColor", bgfx::UniformType::Vec4);

			if (!bgfx::isValid(m_debugColorUniform))
			{
				std::cerr << "Failed to create debug color uniform!" << std::endl;
				return false;
			}

			// Load debug shaders with fallback
			if (!loadDebugShaders())
			{
				std::cerr << "WARNING: Debug shaders failed to load, some debug modes unavailable" << std::endl;
				// Don't return false - we can still do some debugging without shaders
			}

			// Create debug geometry
			createDebugGeometry();
			std::cout << "Debug rendering system initialized" << std::endl;
			return true;
		}

		bool VoxelRenderer::loadDebugShaders()
		{
			ShaderManager* shaderMgr = ShaderManager::Get();

			if (!shaderMgr)
			{
				std::cerr << "No shader manager available for debug shaders!" << std::endl;
				return false;
			}

			// Get renderer directory
			std::string rendererDir;
			bgfx::RendererType::Enum rendererType = bgfx::getRendererType();

			switch (rendererType)
			{
				case bgfx::RendererType::Direct3D11:
					rendererDir = "dx11";
					break;
				case bgfx::RendererType::Direct3D12:
					rendererDir = "dx12";
					break;
				case bgfx::RendererType::OpenGL:
				case bgfx::RendererType::OpenGLES:
					rendererDir = "glsl";
					break;
				case bgfx::RendererType::Vulkan:
					rendererDir = "spirv";
					break;
				case bgfx::RendererType::Metal:
					rendererDir = "metal";
					break;
				default:
					std::cerr << "ERROR: Unsupported renderer type: "
						<< bgfx::getRendererName(rendererType) << std::endl;
					return false;
			}

			std::string shaderDir = s_fileSystem.JoinPaths(s_fileSystem.JoinPaths("shaders", "compiled"), rendererDir);

			// Try to load debug shaders
			std::cout << "Loading debug shaders from: " << shaderDir << std::endl;

			// Load simple flat color shader
			std::string vsDebugPath = s_fileSystem.JoinPaths(shaderDir, "vs_debug_simple.bin");
			std::string s_fileSystemDebugPath = s_fileSystem.JoinPaths(shaderDir, "fs_debug_flat.bin");

			if (s_fileSystem.FileExists(vsDebugPath) && s_fileSystem.FileExists(s_fileSystemDebugPath))
			{
				Shader* debugShader = shaderMgr->loadShader("debug_flat",
															s_fileSystem.GetAbsolutePath(vsDebugPath),
															s_fileSystem.GetAbsolutePath(s_fileSystemDebugPath));

				if (debugShader && debugShader->isValid())
				{
					m_debugFlatColorProgram = debugShader->getHandle();
					std::cout << "Loaded debug flat color shader" << std::endl;
				}
			}

			// Load voxel debug shader (uses existing vertex layout)
			std::string vsVoxelDebugPath = s_fileSystem.JoinPaths(shaderDir, "vs_debug_voxel.bin");
			std::string s_fileSystemVoxelDebugPath = s_fileSystem.JoinPaths(shaderDir, "fs_debug_voxel.bin");

			if (s_fileSystem.FileExists(vsVoxelDebugPath) && s_fileSystem.FileExists(s_fileSystemVoxelDebugPath))
			{
				Shader* voxelDebugShader = shaderMgr->loadShader("debug_voxel",
																 s_fileSystem.GetAbsolutePath(vsVoxelDebugPath),
																 s_fileSystem.GetAbsolutePath(s_fileSystemVoxelDebugPath));

				if (voxelDebugShader && voxelDebugShader->isValid())
				{
					m_debugWireframeProgram = voxelDebugShader->getHandle();
					std::cout << "Loaded debug voxel shader" << std::endl;
				}
			}

			// If no debug shaders loaded, try to use existing shaders as fallback
			if (!bgfx::isValid(m_debugFlatColorProgram) && !bgfx::isValid(m_debugWireframeProgram))
			{
				std::cerr << "No debug shaders available - trying fallback to main shaders" << std::endl;

				// Try to use main voxel shader as fallback
				if (bgfx::isValid(m_opaqueProgram))
				{
					m_debugFlatColorProgram = m_opaqueProgram;
					m_debugWireframeProgram = m_opaqueProgram;
					std::cout << "Using main voxel shader as debug fallback" << std::endl;
					return true;
				}

				return false;
			}

			// Use flat color shader for wireframe if wireframe shader didn't load
			if (!bgfx::isValid(m_debugWireframeProgram) && bgfx::isValid(m_debugFlatColorProgram))
			{
				m_debugWireframeProgram = m_debugFlatColorProgram;
			}

			return true;
		}

		void VoxelRenderer::createDebugGeometry()
		{
			// Create chunk bounds wireframe cube
			struct DebugVertex
			{
				float x, y, z;
				uint32_t color;
			};

			// Create vertex layout for debug geometry
			static bgfx::VertexLayout debugLayout;
			debugLayout.begin()
				.add(bgfx::Attrib::Position, 3, bgfx::AttribType::Float)
				.add(bgfx::Attrib::Color0, 4, bgfx::AttribType::Uint8, true)
				.end();

			// Chunk bounds vertices (unit cube, will be scaled)
			DebugVertex vertices[] = {
				// Bottom face
				{0.0f, 0.0f, 0.0f, 0xFFFFFFFF},
				{1.0f, 0.0f, 0.0f, 0xFFFFFFFF},
				{1.0f, 0.0f, 1.0f, 0xFFFFFFFF},
				{0.0f, 0.0f, 1.0f, 0xFFFFFFFF},
				// Top face  
				{0.0f, 1.0f, 0.0f, 0xFFFFFFFF},
				{1.0f, 1.0f, 0.0f, 0xFFFFFFFF},
				{1.0f, 1.0f, 1.0f, 0xFFFFFFFF},
				{0.0f, 1.0f, 1.0f, 0xFFFFFFFF},
			};

			// Line indices for wireframe cube
			uint16_t indices[] = {
				// Bottom face
				0, 1, 1, 2, 2, 3, 3, 0,
				// Top face
				4, 5, 5, 6, 6, 7, 7, 4,
				// Vertical edges
				0, 4, 1, 5, 2, 6, 3, 7
			};

			// Create buffers
			const bgfx::Memory* vbMem = bgfx::alloc(sizeof(vertices));
			memcpy(vbMem->data, vertices, sizeof(vertices));
			m_chunkBoundsVB = bgfx::createVertexBuffer(vbMem, debugLayout);

			const bgfx::Memory* ibMem = bgfx::alloc(sizeof(indices));
			memcpy(ibMem->data, indices, sizeof(indices));
			m_chunkBoundsIB = bgfx::createIndexBuffer(ibMem);

			if (bgfx::isValid(m_chunkBoundsVB) && bgfx::isValid(m_chunkBoundsIB))
			{
				std::cout << "Created debug chunk bounds geometry" << std::endl;
			}
			else
			{
				std::cerr << "Failed to create debug chunk bounds geometry!" << std::endl;
			}
		}

		void VoxelRenderer::submitChunkNormal(const ChunkRenderData& data, const float* modelMatrix, const ChunkPos& pos)
		{
			// Choose shader program - use simple debug shader if forcing
			bgfx::ProgramHandle program = m_debugSettings.forceSimpleShader ?
				m_debugFlatColorProgram : m_opaqueProgram;

			if (!bgfx::isValid(program))
			{
				std::cerr << "WARNING: No valid shader program for normal rendering!" << std::endl;
				return;
			}

			// Render opaque geometry first
			if (bgfx::isValid(data.opaqueVB) && data.opaqueIndexCount > 0)
			{
				bgfx::setTransform(modelMatrix);
				bgfx::setVertexBuffer(0, data.opaqueVB);
				bgfx::setIndexBuffer(data.opaqueIB);

				uint64_t state = BGFX_STATE_WRITE_RGB
					| BGFX_STATE_WRITE_A
					| BGFX_STATE_WRITE_Z
					| BGFX_STATE_DEPTH_TEST_LESS
					| BGFX_STATE_CULL_CCW
					| BGFX_STATE_MSAA;

				if (m_wireframeMode)
				{
					state |= BGFX_STATE_PT_LINES;
				}

				bgfx::setState(state);
				bgfx::submit(0, m_opaqueProgram);

				m_stats.drawCalls++;
				m_stats.trianglesSubmitted += data.opaqueIndexCount / 3;
			}

			// Render foliage geometry (with alpha testing)
			if (bgfx::isValid(data.foliageVB) && data.foliageIndexCount > 0)
			{
				bgfx::setTransform(modelMatrix);
				bgfx::setVertexBuffer(0, data.foliageVB);
				bgfx::setIndexBuffer(data.foliageIB);

				uint64_t state = BGFX_STATE_WRITE_RGB
					| BGFX_STATE_WRITE_A
					| BGFX_STATE_WRITE_Z
					| BGFX_STATE_DEPTH_TEST_LESS
					| BGFX_STATE_ALPHA_REF(0x80) // Alpha testing at 50%
					| BGFX_STATE_MSAA;

				bgfx::setState(state);
				bgfx::submit(0, m_foliageProgram);

				m_stats.drawCalls++;
				m_stats.trianglesSubmitted += data.foliageIndexCount / 3;
			}

			// Render transparent geometry last (with blending)
			if (bgfx::isValid(data.transparentVB) && data.transparentIndexCount > 0)
			{
				bgfx::setTransform(modelMatrix);
				bgfx::setVertexBuffer(0, data.transparentVB);
				bgfx::setIndexBuffer(data.transparentIB);

				uint64_t state = BGFX_STATE_WRITE_RGB
					| BGFX_STATE_WRITE_A
					| BGFX_STATE_DEPTH_TEST_LESS
					| BGFX_STATE_BLEND_ALPHA // Alpha blending
					| BGFX_STATE_MSAA;

				bgfx::setState(state);
				bgfx::submit(0, m_transparentProgram);

				m_stats.drawCalls++;
				m_stats.trianglesSubmitted += data.transparentIndexCount / 3;
			}
		}

		void VoxelRenderer::submitChunkWireframe(const ChunkRenderData& data, const float* modelMatrix, const ChunkPos& pos)
		{
			if (!bgfx::isValid(m_debugWireframeProgram))
			{
				std::cerr << "WARNING: No wireframe shader available!" << std::endl;
				return;
			}

			// Set wireframe color uniform
			float wireframeColor[4] = {
				((m_debugSettings.wireframeColor >> 16) & 0xFF) / 255.0f, // R
				((m_debugSettings.wireframeColor >> 8) & 0xFF) / 255.0f,  // G
				(m_debugSettings.wireframeColor & 0xFF) / 255.0f,         // B
				((m_debugSettings.wireframeColor >> 24) & 0xFF) / 255.0f  // A
			};

			if (bgfx::isValid(m_debugColorUniform))
			{
				bgfx::setUniform(m_debugColorUniform, wireframeColor);
			}

			// Render opaque geometry as wireframe
			if (bgfx::isValid(data.opaqueVB) && data.opaqueIndexCount > 0)
			{
				bgfx::setTransform(modelMatrix);
				bgfx::setVertexBuffer(0, data.opaqueVB);
				bgfx::setIndexBuffer(data.opaqueIB);

				uint64_t state = BGFX_STATE_WRITE_RGB
					| BGFX_STATE_WRITE_A
					| BGFX_STATE_DEPTH_TEST_LESS
					| BGFX_STATE_PT_LINES      // Line primitive type
					| BGFX_STATE_LINEAA        // Anti-aliased lines
					| BGFX_STATE_BLEND_ALPHA   // Alpha blending for wireframe overlay
					| BGFX_STATE_MSAA;

				bgfx::setState(state);
				bgfx::submit(0, m_debugWireframeProgram);

				m_stats.drawCalls++;

				std::cout << "Rendered wireframe for chunk with " << data.opaqueIndexCount / 3 << " triangles" << std::endl;
			}
		}

		void VoxelRenderer::submitChunkFlatColor(const ChunkRenderData& data, const float* modelMatrix, const ChunkPos& pos)
		{
			if (!bgfx::isValid(m_debugFlatColorProgram))
			{
				std::cerr << "WARNING: No flat color shader available!" << std::endl;
				return;
			}

			// Generate unique color per chunk based on position
			uint32_t chunkHash = (pos.pos.x * 73856093) ^ (pos.pos.y * 19349663) ^ (pos.pos.z * 83492791);
			float chunkColor[4] = {
				((chunkHash >> 16) & 0xFF) / 255.0f,
				((chunkHash >> 8) & 0xFF) / 255.0f,
				(chunkHash & 0xFF) / 255.0f,
				1.0f
			};

			if (bgfx::isValid(m_debugColorUniform))
			{
				bgfx::setUniform(m_debugColorUniform, chunkColor);
			}

			// Render with flat color
			if (bgfx::isValid(data.opaqueVB) && data.opaqueIndexCount > 0)
			{
				bgfx::setTransform(modelMatrix);
				bgfx::setVertexBuffer(0, data.opaqueVB);
				bgfx::setIndexBuffer(data.opaqueIB);

				uint64_t state = BGFX_STATE_WRITE_RGB
					| BGFX_STATE_WRITE_A
					| BGFX_STATE_WRITE_Z
					| BGFX_STATE_DEPTH_TEST_LESS
					| BGFX_STATE_CULL_CCW
					| BGFX_STATE_MSAA;

				bgfx::setState(state);
				bgfx::submit(0, m_debugFlatColorProgram);

				m_stats.drawCalls++;
				m_stats.trianglesSubmitted += data.opaqueIndexCount / 3;

				std::cout << "Rendered flat color chunk (" << pos.pos.x << "," << pos.pos.y << "," << pos.pos.z
					<< ") with color (" << chunkColor[0] << "," << chunkColor[1] << "," << chunkColor[2] << ")" << std::endl;
			}
		}

		void VoxelRenderer::submitChunkBufferTypes(const ChunkRenderData& data, const float* modelMatrix, const ChunkPos& pos)
		{
			if (!bgfx::isValid(m_debugFlatColorProgram)) return;

			// Render each buffer type with different colors
			// Opaque = Red
			if (bgfx::isValid(data.opaqueVB) && data.opaqueIndexCount > 0)
			{
				float red[4] = { 1.0f, 0.0f, 0.0f, 1.0f };
				bgfx::setUniform(m_debugColorUniform, red);

				bgfx::setTransform(modelMatrix);
				bgfx::setVertexBuffer(0, data.opaqueVB);
				bgfx::setIndexBuffer(data.opaqueIB);

				uint64_t state = BGFX_STATE_WRITE_RGB
					| BGFX_STATE_WRITE_A
					| BGFX_STATE_WRITE_Z
					| BGFX_STATE_DEPTH_TEST_LESS
					| BGFX_STATE_CULL_CCW
					| BGFX_STATE_MSAA;

				bgfx::setState(state);
				bgfx::submit(0, m_debugFlatColorProgram);
				m_stats.drawCalls++;
			}

			// Transparent = Blue  
			if (bgfx::isValid(data.transparentVB) && data.transparentIndexCount > 0)
			{
				float blue[4] = { 0.0f, 0.0f, 1.0f, 0.7f };
				bgfx::setUniform(m_debugColorUniform, blue);

				bgfx::setTransform(modelMatrix);
				bgfx::setVertexBuffer(0, data.transparentVB);
				bgfx::setIndexBuffer(data.transparentIB);

				uint64_t state = BGFX_STATE_WRITE_RGB
					| BGFX_STATE_WRITE_A
					| BGFX_STATE_DEPTH_TEST_LESS
					| BGFX_STATE_BLEND_ALPHA
					| BGFX_STATE_MSAA;

				bgfx::setState(state);
				bgfx::submit(0, m_debugFlatColorProgram);
				m_stats.drawCalls++;
			}

			// Foliage = Green
			if (bgfx::isValid(data.foliageVB) && data.foliageIndexCount > 0)
			{
				float green[4] = { 0.0f, 1.0f, 0.0f, 1.0f };
				bgfx::setUniform(m_debugColorUniform, green);

				bgfx::setTransform(modelMatrix);
				bgfx::setVertexBuffer(0, data.foliageVB);
				bgfx::setIndexBuffer(data.foliageIB);

				uint64_t state = BGFX_STATE_WRITE_RGB
					| BGFX_STATE_WRITE_A
					| BGFX_STATE_WRITE_Z
					| BGFX_STATE_DEPTH_TEST_LESS
					| BGFX_STATE_MSAA;

				bgfx::setState(state);
				bgfx::submit(0, m_debugFlatColorProgram);
				m_stats.drawCalls++;
			}
		}

		void VoxelRenderer::renderChunkBounds(const ChunkPos& pos, const float* modelMatrix)
		{
			if (!bgfx::isValid(m_chunkBoundsVB)) return;

			// Set chunk bounds color
			float boundsColor[4] = {
				((m_debugSettings.chunkBoundsColor >> 16) & 0xFF) / 255.0f,
				((m_debugSettings.chunkBoundsColor >> 8) & 0xFF) / 255.0f,
				(m_debugSettings.chunkBoundsColor & 0xFF) / 255.0f,
				((m_debugSettings.chunkBoundsColor >> 24) & 0xFF) / 255.0f
			};

			if (bgfx::isValid(m_debugColorUniform))
			{
				bgfx::setUniform(m_debugColorUniform, boundsColor);
			}

			bgfx::setTransform(modelMatrix);
			bgfx::setVertexBuffer(0, m_chunkBoundsVB);
			bgfx::setIndexBuffer(m_chunkBoundsIB);

			uint64_t state = BGFX_STATE_WRITE_RGB
				| BGFX_STATE_DEPTH_TEST_LESS
				| BGFX_STATE_PT_LINES
				| BGFX_STATE_BLEND_ALPHA
				| BGFX_STATE_MSAA;

			bgfx::setState(state);

			if (bgfx::isValid(m_debugWireframeProgram))
			{
				bgfx::submit(0, m_debugWireframeProgram);
				m_stats.drawCalls++;
			}
		}

		// ============================================================================
		// Debug Rendering Methods (simplified implementations)
		// ============================================================================

		void VoxelRenderer::drawDebugBox(const glm::vec3& min, const glm::vec3& max, uint32_t color)
		{
			// TODO: Implement debug box rendering
			// Requires creating debug geometry and using a debug shader
		}

		void VoxelRenderer::drawDebugLine(const glm::vec3& start, const glm::vec3& end, uint32_t color)
		{
			// TODO: Implement debug line rendering
		}

		void VoxelRenderer::drawDebugSphere(const glm::vec3& center, float radius, uint32_t color)
		{
			// TODO: Implement debug sphere rendering
		}

		// Public interface methods
		void VoxelRenderer::setDebugRenderMode(DebugRenderMode mode)
		{
			m_debugSettings.renderMode = mode;
			std::cout << "Debug render mode set to: " << static_cast<int>(mode) << std::endl;
		}

		void VoxelRenderer::toggleWireframe()
		{
			m_debugSettings.showWireframe = !m_debugSettings.showWireframe;
			std::cout << "Wireframe " << (m_debugSettings.showWireframe ? "enabled" : "disabled") << std::endl;
		}

		void VoxelRenderer::toggleChunkBounds()
		{
			m_debugSettings.showChunkBounds = !m_debugSettings.showChunkBounds;
			std::cout << "Chunk bounds " << (m_debugSettings.showChunkBounds ? "enabled" : "disabled") << std::endl;
		}

		void VoxelRenderer::enableForceSimpleShader(bool enable)
		{
			m_debugSettings.forceSimpleShader = enable;
			std::cout << "Force simple shader " << (enable ? "enabled" : "disabled") << std::endl;
		}

	} // namespace Rendering

} // namespace VoxelEngine