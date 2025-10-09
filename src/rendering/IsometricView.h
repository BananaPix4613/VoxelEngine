//#pragma once
//#include "EngineMath.h"
//#include <algorithm>
//#include <vector>
//
//namespace VoxelEngine
//{
//
//	namespace Rendering
//	{
//
//		using namespace Core;
//
//		// ============================================================================
//		// Isometric View Configuration
//		// ============================================================================
//
//		class IsometricView
//		{
//		public:
//			// View configuration
//			struct Config
//			{
//				// Isometric angles (in radians)
//				float angle = 45.0f;   // 45 degrees
//				float yaw = -45.0f;    // -45 degrees
//				float pitch = 30.0f;   // 30 degrees (arctan(1/sqrt(2)) for true isometric
//
//				// Chunk render distance
//				int renderDistance = 6;
//
//				// Orthographic projection settings
//				//float viewWidth = 64.0f;  // Width of view in world units at zoom 1.0
//				float orthoLeft, orthoRight;
//				float orthoBottom, orthoTop;
//				float nearPlane = -1000.0f; // Far negative for isometric
//				float farPlane = 1000.0f;
//
//				// Zoom settings
//				float minZoom = 0.1f;       // Far out bird's eye
//				float maxZoom = 5.0f;       // Close detail view
//				float zoomSpeed = 0.1f;     // Zoom change per scroll unit
//
//				// View constraints
//				float minWorldY = -256.0f;  // Lowest viewable Y
//				float maxWorldY = 512.0f;   // Highest viewable Y
//
//				// Screen settings
//				int screenWidth = 1920;
//				int screenHeight = 1080;
//			};
//
//			// View state
//			struct ViewState
//			{
//				glm::vec2 centerWorld; // World position at screen center (X, Z)
//				float viewY;           // Y level we're looking at
//				float zoom;            // Current zoom level (1.0 = default)
//
//				// Computed matrices
//				glm::mat4 viewMatrix;
//				glm::mat4 projMatrix;
//				bool viewDirty = true;
//				bool projDirty = true;
//
//				// Viewport info
//				int width;
//				int height;
//				float aspect;
//			};
//
//		private:
//			Config config;
//			ViewState state;
//
//			// Frustum for culling
//			Frustum frustum;
//			bool frustumDirty = true;
//
//			// Smooth movement
//			glm::vec2 targetCenter;
//			float targetZoom;
//			float targetY;
//			bool smoothingEnabled = true;
//			float smoothingFactor = 0.15f;
//
//		public:
//			IsometricView(const Config& cfg = Config());
//
//			// ========== View Control ==========
//
//			// Set view center in world coordinates
//			void setCenter(float worldX, float worldZ);
//			void setCenter(const glm::vec2& worldPos)
//			{
//				setCenter(worldPos.x, worldPos.y);
//			}
//
//			// Set Y level to focus on
//			void setViewY(float y);
//
//			// Zoom control
//			void setZoom(float zoom);
//			void zoomIn(float amount = 1.0f);
//			void zoomOut(float amount = 1.0f);
//			void zoomTo(float targetZoom, bool immediate = false);
//
//			// Pan view by world units
//			void pan(float deltaX, float deltaZ);
//			void panScreen(float screenDX, float screenDY);
//
//			// Rotation
//			void rotate(int steps);
//
//			// Update view (call once per frame for smooth movement)
//			void update(float deltaTime);
//
//			// ========== Coordinate Conversions ==========
//
//			// Convert world position to screen coordinates
//			glm::vec2 worldToScreen(const glm::vec3& worldPos) const;
//			glm::vec2 worldToScreen(float x, float y, float z) const
//			{
//				return worldToScreen(glm::vec3(x, y, z));
//			}
//
//			// Convert screen to world ray (for picking)
//			Ray screenToWorldRay(const glm::vec2& screenPos) const;
//
//			// Get world position at screen point and Y level
//			glm::vec3 screenToWorld(const glm::vec2& screenPos, float atY);
//
//			// Convert chunk position to screen (for culling)
//			glm::vec2 chunkToScreen(const ChunkPos& chunk) const;
//
//			// ========== Visibility Testing ==========
//
//			// Check if point is visible
//			bool isPointVisible(const glm::vec3& worldPos) const;
//
//			// Check if chunk is visible (diamond pattern for isometric)
//			bool isChunkVisible(const ChunkPos& chunk) const;
//
//			// Check if AABB is visible
//			bool isBoxVisible(const AABB& box) const;
//
//			// Get visible chunk range (for loading)
//			void getVisibleChunkRange(ChunkPos& minChunk, ChunkPos& maxChunk) const;
//
//			// Get list of potentially visible chunks
//			std::vector<ChunkPos> getVisibleChunks() const;
//
//			// ========== LOD Calculations ==========
//
//			// Get LOD level for a chunk (0 = full detail, higher = less detail
//			int getChunkLOD(const ChunkPos& chunk) const;
//
//			// Get render distance for current zoom
//			int getRenderDistance() const;
//
//			// Should use raymarching for this chunk?
//			bool shouldRaymarch(const ChunkPos& chunk) const;
//
//			// ========== Matrix Access ==========
//
//			const glm::mat4& getViewMatrix() const
//			{
//				return state.viewMatrix;
//			}
//			const glm::mat4& getProjectionMatrix() const
//			{
//				return state.projMatrix;
//			}
//
//			// Rebuild matrices (called automatically when view changes)
//			void updateViewMatrix();
//			void updateProjMatrix();
//
//			// ========== Configuration ==========
//
//			const Config& getConfig() const
//			{
//				return config;
//			}
//			void setConfig(const Config& cfg)
//			{
//				config = cfg;
//			}
//
//			// Screen size (affects projection)
//			void setScreenSize(int width, int height);
//
//			// Smoothing control
//			void setSmoothingEnabled(bool enabled)
//			{
//				smoothingEnabled = enabled;
//			}
//			void setSmoothingFactor(float factor)
//			{
//				smoothingFactor = factor;
//			}
//
//			// ========== State Access ==========
//
//			const ViewState& getState() const
//			{
//				return state;
//			}
//			glm::vec2 getCenter() const
//			{
//				return state.centerWorld;
//			}
//			float getZoom() const
//			{
//				return state.zoom;
//			}
//			float getViewY() const
//			{
//				return state.viewY;
//			}
//
//			// Get visible world bounds at current zoom
//			AABB getVisibleBounds() const;
//
//			// Get approximate number of chunks visible
//			int getApproximateVisibleChunks() const;
//
//		private:
//			// Update frustum planes for culling
//			void updateFrustum();
//
//			// Calculate diamond distance for isometric culling
//			float diamondDistance(const ChunkPos& chunk) const;
//
//			// Smooth interpolation helpers
//			void applySmoothingToCenter(float deltaTime);
//			void applySmoothingToZoom(float deltaTime);
//		};
//
//		// ============================================================================
//		// Zoom Level Manager (for LOD and loading)
//		// ============================================================================
//
//		class ZoomLevelManager
//		{
//		public:
//			struct ZoomLevel
//			{
//				float minZoom;
//				float maxZoom;
//				int chunkRadius;           // How many chunks to load
//				int verticalChunks;        // How many Y-levels to load
//				int lodLevel;              // 0 = full detail, higher = less
//				bool useRaymarching;       // Use raymarching for distant chunks
//				float meshSimplification;  // Vertex reduction factor
//			};
//
//		private:
//			std::vector<ZoomLevel> levels;
//			mutable int currentLevel = 0;
//
//		public:
//			ZoomLevelManager();
//
//			// Add zoom level configuration
//			void addLevel(const ZoomLevel& level);
//
//			// Get current level based on zoom
//			const ZoomLevel& getLevel(float zoom) const;
//			int getLevelIndex(float zoom) const;
//
//			// Get loading parameters for zoom
//			int getChunkRadius(float zoom) const;
//			int getVerticalChunks(float zoom) const;
//			int getLODLevel(float zoom) const;
//
//			// Check if should transition rendering mode
//			bool shouldUseRaymarching(float zoom) const;
//
//			// Default configuration for isometric view
//			static ZoomLevelManager createDefault();
//		};
//
//		// ============================================================================
//		// View Frustum Culler (optimized for isometric)
//		// ============================================================================
//
//		class IsometricCuller
//		{
//		private:
//			const IsometricView* view;
//
//			// Cached values for current frame
//			mutable glm::vec2 viewCenter;
//			mutable float viewZoom;
//			mutable float diamondRadius;
//			mutable bool cacheValid = false;
//
//			void updateCache() const;
//
//		public:
//			IsometricCuller(const IsometricView* view) : view(view)
//			{
//			}
//
//			// Invalidate cache when view changes
//			void invalidate()
//			{
//				cacheValid = false;
//			}
//
//			// Fast chunk culling using diamond pattern
//			bool isChunkVisible(const ChunkPos& chunk) const;
//
//			// Get chunks in diamond pattern around center
//			std::vector<ChunkPos> getChunksInDiamond(const ChunkPos& center, int radius) const;
//
//			// Sort chunks by distance for loading priority
//			void sortByDistance(std::vector<ChunkPos>& chunks) const;
//
//			// Get priority for chunk loading (lower = higher priority)
//			float getChunkPriority(const ChunkPos& chunk) const;
//		};
//
//	} // namespace Rendering
//
//} // namespace VoxelEngine