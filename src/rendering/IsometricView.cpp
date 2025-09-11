#include "IsometricView.h"
#include <cmath>
#include <algorithm>

namespace VoxelEngine
{

	namespace Rendering
	{

		using namespace Core;

		// ============================================================================
		// IsometricView Implementation
		// ============================================================================

		IsometricView::IsometricView(const Config& cfg) : config(cfg)
		{
			// Initialize state
			state.centerWorld = Vec2(0.0f, 0.0f);
			state.viewY = 0.0f;
			state.zoom = 1.0f;
			state.width = config.screenWidth;
			state.height = config.screenHeight;
			state.aspect = static_cast<float>(state.width) / static_cast<float>(state.height);

			// Initialize targets for smooth movement
			targetCenter = state.centerWorld;
			targetZoom = state.zoom;
			targetY = state.viewY;

			updateMatrices();
		}

		// ========== View Control ==========

		void IsometricView::setCenter(float worldX, float worldZ)
		{
			targetCenter = Vec2(worldX, worldZ);
			if (!smoothingEnabled)
			{
				state.centerWorld = targetCenter;
				updateMatrices();
			}
		}

		void IsometricView::setViewY(float y)
		{
			targetY = std::clamp(y, config.minWorldY, config.maxWorldY);
			if (!smoothingEnabled)
			{
				state.viewY = targetY;
				updateMatrices();
			}
		}

		void IsometricView::setZoom(float zoom)
		{
			targetZoom = std::clamp(zoom, config.minZoom, config.maxZoom);
			if (!smoothingEnabled)
			{
				state.zoom = targetZoom;
				updateMatrices();
			}
		}

		void IsometricView::zoomIn(float amount)
		{
			setZoom(targetZoom * (1.0f + config.zoomSpeed * amount));
		}

		void IsometricView::zoomOut(float amount)
		{
			setZoom(targetZoom / (1.0f + config.zoomSpeed * amount));
		}

		void IsometricView::zoomTo(float targetZoom, bool immediate)
		{
			this->targetZoom = std::clamp(targetZoom, config.minZoom, config.maxZoom);
			if (immediate || !smoothingEnabled)
			{
				state.zoom = this->targetZoom;
				updateMatrices();
			}
		}

		void IsometricView::pan(float deltaX, float deltaZ)
		{
			targetCenter = targetCenter + Vec2(deltaX, deltaZ);
			if (!smoothingEnabled)
			{
				state.centerWorld = targetCenter;
				updateMatrices();
			}
		}

		void IsometricView::panScreen(float screenDX, float screenDY)
		{
			// Convert screen delta to world delta at current zoom
			float worldScale = config.viewWidth / state.zoom / state.width;

			// Account for isometric projection - screen movement isn't 1:1 with world movement
			float cosYaw = std::cos(config.yaw);
			float sinYaw = std::sin(config.yaw);

			float worldDX = (screenDX * cosYaw - screenDY * sinYaw) * worldScale;
			float worldDZ = (screenDX * sinYaw + screenDY * cosYaw) * worldScale;

			pan(worldDX, worldDZ);
		}

		void IsometricView::update(float deltaTime)
		{
			bool changed = false;

			if (smoothingEnabled)
			{
				// Smooth center movement
				Vec2 centerDiff = targetCenter - state.centerWorld;
				if (centerDiff.lengthSquared() > 0.001f)
				{
					state.centerWorld = state.centerWorld + centerDiff * smoothingFactor;
					changed = true;
				}

				// Smooth zoom
				float zoomDiff = targetZoom - state.zoom;
				if (std::abs(zoomDiff) > 0.001f)
				{
					state.zoom += zoomDiff * smoothingFactor;
					changed = true;
				}

				// Smooth Y level
				float yDiff = targetY - state.viewY;
				if (std::abs(yDiff) > 0.001f)
				{
					state.viewY += yDiff * smoothingFactor;
					changed = true;
				}
			}

			if (changed)
			{
				updateMatrices();
			}
		}

		// ========== Coordinate Conversions ==========

		Vec2 IsometricView::worldToScreen(const Vec3& worldPos) const
		{
			Vec4 clipPos = state.viewProjMatrix * Vec4(worldPos, 1.0f);

			// Convert from NDC to screen coordinates
			float screenX = (clipPos.x + 1.0f) * 0.5f * state.width;
			float screenY = (1.0f - clipPos.y) * 0.5f * state.height; // Flip Y for screen coordinates

			return Vec2(screenX, screenY);
		}

		Ray IsometricView::screenToWorldRay(const Vec2& screenPos) const
		{
			// Convert screen to NDC
			float ndcX = (screenPos.x / state.width) * 2.0f - 1.0f;
			float ndcY = 1.0f - (screenPos.y / state.height) * 2.0f;

			// For orthographic projection, ray direction is constant
			Vec3 rayDir = Vec3(
				std::sin(config.yaw) * std::cos(config.pitch),
				-std::sin(config.pitch),
				std::cos(config.yaw) * std::cos(config.pitch)
			);

			// Calculate ray origin using inverse projection
			Vec4 nearPoint = state.invViewProjMatrix * Vec4(ndcX, ndcY, -1.0f, 1.0f);
			Vec3 rayOrigin = Vec3(nearPoint.x, nearPoint.y, nearPoint.z);

			return Ray(rayOrigin, rayDir);
		}

		Vec3 IsometricView::screenToWorld(const Vec2& screenPos, float atY) const
		{
			Ray ray = screenToWorldRay(screenPos);

			// Intersect ray with plane at Y = atY
			if (std::abs(ray.direction.y) < 0.001f)
			{
				// Ray is parallel to plane, return point at ray origin Y
				return ray.origin;
			}

			float t = (atY - ray.origin.y) / ray.direction.y;
			return ray.pointAt(t);
		}

		Vec2 IsometricView::chunkToScreen(const ChunkPos& chunk) const
		{
			Vec3 chunkCenter = Vec3(
				chunk.x * CHUNK_SIZE + CHUNK_SIZE * 0.5f,
				state.viewY,
				chunk.z * CHUNK_SIZE + CHUNK_SIZE * 0.5f
			);
			return worldToScreen(chunkCenter);
		}

		// ========== Visibility Testing ==========

		bool IsometricView::isPointVisible(const Vec3& worldPos) const
		{
			Vec2 screenPos = worldToScreen(worldPos);
			return screenPos.x >= 0 && screenPos.x < state.width &&
				screenPos.y >= 0 && screenPos.y < state.height;
		}

		bool IsometricView::isChunkVisible(const ChunkPos& chunk) const
		{
			// Use diamond distance for isometric culling
			float distance = diamondDistance(chunk);
			float maxDistance = getRenderDistance();

			if (distance > maxDistance) return false;

			// Check if chunk center is roughly on screen
			Vec2 screenPos = chunkToScreen(chunk);
			float margin = CHUNK_SIZE * state.zoom; // Add margin for chunk size

			return screenPos.x >= -margin && screenPos.x < state.width + margin &&
				screenPos.y >= -margin && screenPos.y < state.height + margin;
		}

		bool IsometricView::isBoxVisible(const AABB& box) const
		{
			// Test box corners against view frustum
			Vec3 corners[8] = {
				Vec3(box.min.x, box.min.y, box.min.z),
				Vec3(box.max.x, box.min.y, box.min.z),
				Vec3(box.min.x, box.max.y, box.min.z),
				Vec3(box.max.x, box.max.y, box.min.z),
				Vec3(box.min.x, box.min.y, box.max.z),
				Vec3(box.max.x, box.min.y, box.max.z),
				Vec3(box.min.x, box.max.y, box.max.z),
				Vec3(box.max.x, box.max.y, box.max.z)
			};

			// Check if any corner is visible
			for (const auto& corner : corners)
			{
				if (isPointVisible(corner)) return true;
			}

			return false;
		}

		void IsometricView::getVisibleChunkRange(ChunkPos& minChunk, ChunkPos& maxChunk) const
		{
			float distance = getRenderDistance();
			int chunkRadius = static_cast<int>(std::ceil(distance / CHUNK_SIZE)) + 1;

			ChunkPos centerChunk = VoxelPos(
				static_cast<int32_t>(state.centerWorld.x),
				static_cast<int32_t>(state.viewY),
				static_cast<int32_t>(state.centerWorld.y)
			).toChunk();

			minChunk = ChunkPos(
				centerChunk.x - chunkRadius,
				std::max(centerChunk.y - 2, static_cast<int32_t>(config.minWorldY / CHUNK_SIZE)),
				centerChunk.z - chunkRadius
			);

			maxChunk = ChunkPos(
				centerChunk.x + chunkRadius,
				std::min(centerChunk.y + 2, static_cast<int32_t>(config.maxWorldY / CHUNK_SIZE)),
				centerChunk.z + chunkRadius
			);
		}

		std::vector<ChunkPos> IsometricView::getVisibleChunks() const
		{
			std::vector<ChunkPos> chunks;
			ChunkPos minChunk, maxChunk;
			getVisibleChunkRange(minChunk, maxChunk);

			for (int32_t y = minChunk.y; y <= maxChunk.y; ++y)
			{
				for (int32_t x = minChunk.x; x <= maxChunk.x; ++x)
				{
					for (int32_t z = minChunk.z; z <= maxChunk.z; ++z)
					{
						ChunkPos chunk(x, y, z);
						if (isChunkVisible(chunk))
						{
							chunks.push_back(chunk);
						}
					}
				}
			}

			return chunks;
		}

		// ========== LOD Calculations ==========

		int IsometricView::getChunkLOD(const ChunkPos& chunk) const
		{
			float distance = diamondDistance(chunk);
			float baseDistance = config.viewWidth / state.zoom;

			if (distance < baseDistance * 0.5f) return 0; // Full detail
			if (distance < baseDistance * 1.0f) return 1; // Medium detail
			if (distance < baseDistance * 2.0f) return 2; // Low detail
			return 3; // Raymarched/very low detail
		}

		float IsometricView::getRenderDistance() const
		{
			// Base distance scales with view width and zoom
			float baseDistance = config.viewWidth / state.zoom;

			// Add padding for smooth transitions
			return baseDistance * 1.5f;
		}

		bool IsometricView::shouldRaymarch(const ChunkPos& chunk) const
		{
			return getChunkLOD(chunk) >= 3;
		}

		// ========== Matrix Management ==========

		void IsometricView::updateMatrices()
		{
			// Create isometric view matrix
			Vec3 eye = Vec3(
				state.centerWorld.x,
				state.viewY + 100.0f, // Position camera above the view point
				state.centerWorld.y
			);

			// Calculate look direction for isometric view
			Vec3 lookDir = Vec3(
				std::sin(config.yaw) * std::cos(config.pitch),
				-std::sin(config.pitch),
				std::cos(config.yaw) * std::cos(config.pitch)
			);

			Vec3 center = eye + lookDir;
			Vec3 up = Vec3(0.0f, 1.0f, 0.0f);

			state.viewMatrix = Mat4::lookAt(eye, center, up);

			// Create orthographic projection scaled by zoom
			float width = config.viewWidth / state.zoom;
			float height = width / state.aspect;

			state.projMatrix = Mat4::orthographic(
				-width * 0.5f, width * 0.5f,
				-height * 0.5f, height * 0.5f,
				config.nearPlane, config.farPlane
			);

			// Combine matrices
			state.viewProjMatrix = state.projMatrix * state.viewMatrix;
			state.invViewProjMatrix = state.viewProjMatrix.inverse();

			// Mark frustum as dirty
			frustumDirty = true;
		}

		void IsometricView::setScreenSize(int width, int height)
		{
			if (state.width != width || state.height != height)
			{
				state.width = width;
				state.height = height;
				state.aspect = static_cast<float>(width) / static_cast<float>(height);
				updateMatrices();
			}
		}

		// ========== State Access ==========

		AABB IsometricView::getVisibleBounds() const
		{
			float width = config.viewWidth / state.zoom;
			float height = width / state.aspect;

			return AABB(
				Vec3(state.centerWorld.x - width * 0.5f, config.minWorldY, state.centerWorld.y - height * 0.5f),
				Vec3(state.centerWorld.x + width * 0.5f, config.maxWorldY, state.centerWorld.y + height * 0.5f)
			);
		}

		int IsometricView::getApproximateVisibleChunks() const
		{
			float distance = getRenderDistance();
			int chunkRadius = static_cast<int>(std::ceil(distance / CHUNK_SIZE));
			int verticalChunks = static_cast<int>(std::ceil((config.maxWorldY - config.minWorldY) / CHUNK_SIZE));

			// Approximate diamond area
			return chunkRadius * chunkRadius * 2 * verticalChunks;
		}

		// ========== Private Helper Methods ==========

		void IsometricView::updateFrustum()
		{
			if (!frustumDirty) return;

			// Extract frustum planes from view-projection matrix
			// This is a simplified approach for orthographic projection
			frustumDirty = false;
		}

		float IsometricView::diamondDistance(const ChunkPos& chunk) const
		{
			// Calculate diamond distance for isometric view
			ChunkPos centerChunk = VoxelPos(
				static_cast<int32_t>(state.centerWorld.x),
				static_cast<int32_t>(state.viewY),
				static_cast<int32_t>(state.centerWorld.y)
			).toChunk();

			int32_t dx = std::abs(chunk.x - centerChunk.x);
			int32_t dz = std::abs(chunk.z - centerChunk.z);
			int32_t dy = std::abs(chunk.y - centerChunk.y);

			// Diamond distance emphasizes X and Z movement over Y
			return (dx + dz) * CHUNK_SIZE + dy * CHUNK_SIZE * 0.5f;
		}

		// ============================================================================
		// ZoomLevelManager Implementation
		// ============================================================================

		ZoomLevelManager::ZoomLevelManager()
		{
			// Default configuration will be set by createDefault()
		}

		void ZoomLevelManager::addLevel(const ZoomLevel& level)
		{
			levels.push_back(level);
			// Sort levels by min zoom
			std::sort(levels.begin(), levels.end(),
					  [](const ZoomLevel& a, const ZoomLevel& b) {
						  return a.minZoom < b.minZoom;
					  });
		}

		const ZoomLevelManager::ZoomLevel& ZoomLevelManager::getLevel(float zoom) const
		{
			for (size_t i = 0; i < levels.size(); ++i)
			{
				if (zoom >= levels[i].minZoom && zoom <= levels[i].maxZoom)
				{
					currentLevel = static_cast<int>(i);
					return levels[i];
				}
			}
			// Return closest level if not found
			currentLevel = static_cast<int>(levels.size() - 1);
			return levels.back();
		}

		int ZoomLevelManager::getLevelIndex(float zoom) const
		{
			getLevel(zoom); // Updates currentLevel
			return currentLevel;
		}

		int ZoomLevelManager::getChunkRadius(float zoom) const
		{
			return getLevel(zoom).chunkRadius;
		}

		int ZoomLevelManager::getVerticalChunks(float zoom) const
		{
			return getLevel(zoom).verticalChunks;
		}

		int ZoomLevelManager::getLODLevel(float zoom) const
		{
			return getLevel(zoom).lodLevel;
		}

		bool ZoomLevelManager::shouldUseRaymarching(float zoom) const
		{
			return getLevel(zoom).useRaymarching;
		}

		ZoomLevelManager ZoomLevelManager::createDefault()
		{
			ZoomLevelManager manager;

			// High detail - close zoom
			manager.addLevel({ 0.1f, 0.5f, 4, 3, 0, false, 1.0f });

			// Medium detail
			manager.addLevel({ 0.5f, 1.5f, 8, 4, 1, false, 0.8f });

			// Low detail
			manager.addLevel({ 1.5f, 3.0f, 16, 5, 2, false, 0.6f });

			// Very low detail - far zoom
			manager.addLevel({ 3.0f, 5.0f, 32, 6, 3, true, 0.4f });

			return manager;
		}

		// ============================================================================
		// IsometricCuller Implementation
		// ============================================================================

		void IsometricCuller::updateCache() const
		{
			if (cacheValid) return;

			viewCenter = view->getCenter();
			viewZoom = view->getZoom();
			diamondRadius = view->getRenderDistance() / CHUNK_SIZE;
			cacheValid = true;
		}

		bool IsometricCuller::isChunkVisible(const ChunkPos& chunk) const
		{
			updateCache();

			ChunkPos centerChunk = VoxelPos(
				static_cast<int32_t>(viewCenter.x),
				static_cast<int32_t>(view->getViewY()),
				static_cast<int32_t>(viewCenter.y)
			).toChunk();

			// Diamond distance check
			int32_t dx = std::abs(chunk.x - centerChunk.x);
			int32_t dz = std::abs(chunk.z - centerChunk.z);
			int32_t dy = std::abs(chunk.y - centerChunk.y);

			float distance = dx + dz + dy * 0.5f;
			return distance <= diamondRadius;
		}

		std::vector<ChunkPos> IsometricCuller::getChunksInDiamond(const ChunkPos& center, int radius) const
		{
			std::vector<ChunkPos> chunks;

			for (int32_t y = center.y - 2; y <= center.y + 2; ++y)
			{
				for (int32_t x = center.x - radius; x <= center.x + radius; ++x)
				{
					for (int32_t z = center.z - radius; z <= center.z + radius; ++z)
					{
						int32_t dx = std::abs(x - center.x);
						int32_t dz = std::abs(z - center.z);

						if (dx + dz <= radius)
						{
							chunks.emplace_back(x, y, z);
						}
					}
				}
			}

			return chunks;
		}

		void IsometricCuller::sortByDistance(std::vector<ChunkPos>& chunks) const
		{
			updateCache();

			ChunkPos centerChunk = VoxelPos(
				static_cast<int32_t>(viewCenter.x),
				static_cast<int32_t>(view->getViewY()),
				static_cast<int32_t>(viewCenter.y)
			).toChunk();

			std::sort(chunks.begin(), chunks.end(),
					  [&](const ChunkPos& a, const ChunkPos& b) {
						  return a.manhattanDistance(centerChunk) < b.manhattanDistance(centerChunk);
					  });
		}

		float IsometricCuller::getChunkPriority(const ChunkPos& chunk) const
		{
			updateCache();
			
			ChunkPos centerChunk = VoxelPos(
				static_cast<int32_t>(viewCenter.x),
				static_cast<int32_t>(view->getViewY()),
				static_cast<int32_t>(viewCenter.y)
			).toChunk();

			// Lower values = higher priority
			return static_cast<float>(chunk.manhattanDistance(centerChunk));
		}

	} // namespace Rendering

} // namespace VoxelEngine