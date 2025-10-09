//#include "IsometricView.h"
//#include <cmath>
//#include <algorithm>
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
//		// IsometricView Implementation
//		// ============================================================================
//
//		IsometricView::IsometricView(const Config& cfg) : config(cfg)
//		{
//			// Initialize state
//			state.centerWorld = glm::vec2(0.0f, 0.0f);
//			state.viewY = 0.0f;
//			state.zoom = 1.0f;
//			state.width = config.screenWidth;
//			state.height = config.screenHeight;
//			state.aspect = static_cast<float>(state.width) / static_cast<float>(state.height);
//
//			// Initialize targets for smooth movement
//			targetCenter = state.centerWorld;
//			targetZoom = state.zoom;
//			targetY = state.viewY;
//		}
//
//		// ========== View Control ==========
//
//		void IsometricView::setCenter(float worldX, float worldZ)
//		{
//			if (state.viewDirty) updateViewMatrix();
//			if (state.projDirty) updateProjMatrix();
//
//			targetCenter = glm::vec2(worldX, worldZ);
//			if (!smoothingEnabled)
//			{
//				state.centerWorld = targetCenter;
//			}
//
//			state.viewDirty = true;
//			frustumDirty = true;
//		}
//
//		void IsometricView::setViewY(float y)
//		{
//			if (state.viewDirty) updateViewMatrix();
//			if (state.projDirty) updateProjMatrix();
//
//			targetY = std::clamp(y, config.minWorldY, config.maxWorldY);
//			if (!smoothingEnabled)
//			{
//				state.viewY = targetY;
//			}
//
//			state.viewDirty = true;
//			frustumDirty = true;
//		}
//
//		void IsometricView::setZoom(float zoom)
//		{
//			if (state.viewDirty) updateViewMatrix();
//			if (state.projDirty) updateProjMatrix();
//
//			targetZoom = std::clamp(zoom, config.minZoom, config.maxZoom);
//			if (!smoothingEnabled)
//			{
//				state.zoom = targetZoom;
//			}
//
//			state.viewDirty = true;
//			frustumDirty = true;
//		}
//
//		void IsometricView::zoomIn(float amount)
//		{
//			setZoom(targetZoom * (1.0f + config.zoomSpeed * amount));
//		}
//
//		void IsometricView::zoomOut(float amount)
//		{
//			setZoom(targetZoom / (1.0f + config.zoomSpeed * amount));
//		}
//
//		void IsometricView::zoomTo(float targetZoom, bool immediate)
//		{
//			if (state.viewDirty) updateViewMatrix();
//			if (state.projDirty) updateProjMatrix();
//
//			this->targetZoom = std::clamp(targetZoom, config.minZoom, config.maxZoom);
//			if (immediate || !smoothingEnabled)
//			{
//				state.zoom = this->targetZoom;
//			}
//
//			state.viewDirty = true;
//			frustumDirty = true;
//		}
//
//		void IsometricView::pan(float deltaX, float deltaZ)
//		{
//			if (state.viewDirty) updateViewMatrix();
//			if (state.projDirty) updateProjMatrix();
//
//			float rad = glm::radians(config.angle);
//			//targetCenter = targetCenter + glm::vec2(deltaX, deltaZ);
//			targetCenter.x += deltaX * cos(rad) - deltaZ * sin(rad);
//			targetCenter.y += deltaX * sin(rad) + deltaZ * cos(rad);
//			if (!smoothingEnabled)
//			{
//				state.centerWorld = targetCenter;
//			}
//
//			state.viewDirty = true;
//			frustumDirty = true;
//		}
//
//		void IsometricView::panScreen(float screenDX, float screenDY)
//		{
//			// Convert screen delta to world delta at current zoom
//			float worldScale = state.zoom / state.width;
//
//			// Account for isometric projection - screen movement isn't 1:1 with world movement
//			float cosYaw = std::cos(config.yaw);
//			float sinYaw = std::sin(config.yaw);
//
//			float worldDX = (screenDX * cosYaw - screenDY * sinYaw) * worldScale;
//			float worldDZ = (screenDX * sinYaw + screenDY * cosYaw) * worldScale;
//
//			pan(worldDX, worldDZ);
//		}
//
//		void IsometricView::rotate(int steps)
//		{
//			config.angle += static_cast<float>(steps) * 90.0f;
//			config.angle = fmod(config.angle, 360.0f);
//			if (config.angle < 0) config.angle += 360.0f;
//
//			state.viewDirty = true;
//			frustumDirty = true;
//		}
//
//		void IsometricView::update(float deltaTime)
//		{
//			if (smoothingEnabled)
//			{
//				// Smooth center movement
//				glm::vec2 centerDiff = targetCenter - state.centerWorld;
//				if (centerDiff.length() ^ 2 > 0.001f)
//				{
//					state.centerWorld = state.centerWorld + centerDiff * smoothingFactor;
//				}
//
//				// Smooth zoom
//				float zoomDiff = targetZoom - state.zoom;
//				if (std::abs(zoomDiff) > 0.001f)
//				{
//					state.zoom += zoomDiff * smoothingFactor;
//				}
//
//				// Smooth Y level
//				float yDiff = targetY - state.viewY;
//				if (std::abs(yDiff) > 0.001f)
//				{
//					state.viewY += yDiff * smoothingFactor;
//				}
//			}
//		}
//
//		// ========== Coordinate Conversions ==========
//
//		glm::vec2 IsometricView::worldToScreen(const glm::vec3& worldPos) const
//		{
//			glm::vec4 clipPos = state.projMatrix * state.viewMatrix * glm::vec4(worldPos, 1.0f);
//			glm::vec3 ndc = glm::vec3(clipPos.x / clipPos.w, clipPos.y / clipPos.w, clipPos.z / clipPos.w);
//
//			// Convert from NDC to screen coordinates
//			float screenX = (ndc.x + 1.0f) * 0.5f * state.width;
//			float screenY = (1.0f - ndc.y) * 0.5f * state.height; // Flip Y for screen coordinates
//
//			return glm::vec2(screenX, screenY);
//		}
//		
//		Ray IsometricView::screenToWorldRay(const glm::vec2& screenPos) const
//		{
//			// Convert screen to NDC
//			float ndcX = (screenPos.x / state.width) * 2.0f - 1.0f;
//			float ndcY = 1.0f - (screenPos.y / state.height) * 2.0f;
//
//			// For orthographic projection, ray direction is constant and points from camera to target
//			glm::vec3 target = glm::vec3(state.centerWorld.x, state.viewY, state.centerWorld.y);
//
//			// Calculate camera position (same as in updateMatrices)
//			float distance = 50.0f;
//			glm::vec3 offset = glm::vec3(
//				distance * std::cos(config.yaw) * std::cos(config.pitch),
//				distance * std::sin(config.pitch),
//				distance * std::sin(config.yaw) * std::cos(config.pitch)
//			);
//
//			glm::vec3 eye = glm::vec3(
//				state.centerWorld.x + offset.x,
//				state.viewY + offset.y,
//				state.centerWorld.y + offset.z
//			);
//
//			glm::vec3 rayDir = target - eye;
//			float len = rayDir.length();
//			if (len > 0) rayDir = rayDir * (1.0f / len); // Normalize
//
//			// Calculate ray origin using inverse projection
//			glm::vec4 nearPoint = glm::inverse(state.projMatrix * state.viewMatrix) * glm::vec4(ndcX, ndcY, -1.0f, 1.0f);
//			glm::vec3 rayOrigin = glm::vec3(nearPoint.x, nearPoint.y, nearPoint.z);
//
//			return Ray(rayOrigin, rayDir);
//		}
//
//		glm::vec3 IsometricView::screenToWorld(const glm::vec2& screenPos, float atY)
//		{
//			if (state.viewDirty) updateViewMatrix();
//			if (state.projDirty) updateProjMatrix();
//
//			Ray ray = screenToWorldRay(screenPos);
//
//			// Intersect ray with plane at Y = atY
//			if (std::abs(ray.direction.y) < 0.001f)
//			{
//				// Ray is parallel to plane, return point at ray origin Y
//				return ray.origin;
//			}
//
//			float t = (atY - ray.origin.y) / ray.direction.y;
//			return ray.pointAt(t);
//		}
//
//		glm::vec2 IsometricView::chunkToScreen(const ChunkPos& chunk) const
//		{
//			glm::vec3 chunkCenter = glm::vec3(
//				chunk.x * CHUNK_SIZE + CHUNK_SIZE * 0.5f,
//				state.viewY,
//				chunk.z * CHUNK_SIZE + CHUNK_SIZE * 0.5f
//			);
//			return worldToScreen(chunkCenter);
//		}
//
//		// ========== Visibility Testing ==========
//
//		bool IsometricView::isPointVisible(const glm::vec3& worldPos) const
//		{
//			return frustum.containsPoint(worldPos);
//		}
//
//		bool IsometricView::isChunkVisible(const ChunkPos& chunk) const
//		{
//			// Use diamond distance for isometric culling
//			int distance = (int)std::ceil(diamondDistance(chunk) / CHUNK_SIZE);
//			int maxDistance = getRenderDistance();
//
//			if (distance > maxDistance) return false;
//
//			// Check if chunk center is on screen
//			VoxelPos worldPos = chunk.toWorld();
//			glm::vec3 chunkPos = glm::vec3(worldPos.x, worldPos.y, worldPos.z);
//			return isPointVisible(chunkPos);
//		}
//
//		bool IsometricView::isBoxVisible(const AABB& box) const
//		{
//			return frustum.containsAABB(box);
//		}
//
//		void IsometricView::getVisibleChunkRange(ChunkPos& minChunk, ChunkPos& maxChunk) const
//		{
//			int distance = getRenderDistance();
//
//			ChunkPos centerChunk = VoxelPos(
//				static_cast<int32_t>(state.centerWorld.x),
//				static_cast<int32_t>(state.viewY),
//				static_cast<int32_t>(state.centerWorld.y)
//			).toChunk();
//
//			minChunk = ChunkPos(
//				centerChunk.x - distance,
//				std::max(centerChunk.y - 2, static_cast<int32_t>(config.minWorldY / CHUNK_SIZE)),
//				centerChunk.z - distance
//			);
//
//			maxChunk = ChunkPos(
//				centerChunk.x + distance,
//				std::min(centerChunk.y + 2, static_cast<int32_t>(config.maxWorldY / CHUNK_SIZE)),
//				centerChunk.z + distance
//			);
//		}
//
//		std::vector<ChunkPos> IsometricView::getVisibleChunks() const
//		{
//			std::vector<ChunkPos> chunks;
//			ChunkPos minChunk, maxChunk;
//			getVisibleChunkRange(minChunk, maxChunk);
//
//			for (int32_t y = minChunk.y; y <= maxChunk.y; ++y)
//			{
//				for (int32_t x = minChunk.x; x <= maxChunk.x; ++x)
//				{
//					for (int32_t z = minChunk.z; z <= maxChunk.z; ++z)
//					{
//						ChunkPos chunk(x, y, z);
//						if (isChunkVisible(chunk))
//						{
//							chunks.push_back(chunk);
//						}
//					}
//				}
//			}
//
//			return chunks;
//		}
//
//		// ========== LOD Calculations ==========
//
//		int IsometricView::getChunkLOD(const ChunkPos& chunk) const
//		{
//			float distance = diamondDistance(chunk);
//			float baseDistance = state.zoom;
//
//			if (distance < baseDistance * 0.5f) return 0; // Full detail
//			if (distance < baseDistance * 1.0f) return 1; // Medium detail
//			if (distance < baseDistance * 2.0f) return 2; // Low detail
//			return 3; // Raymarched/very low detail
//		}
//
//		int IsometricView::getRenderDistance() const
//		{
//			// Base distance scales with view width and zoom
//			//float baseDistance = state.zoom;
//
//			// Add padding for smooth transitions
//			//return baseDistance * 1.5f;
//
//			return config.renderDistance;
//		}
//
//		bool IsometricView::shouldRaymarch(const ChunkPos& chunk) const
//		{
//			return getChunkLOD(chunk) >= 3;
//		}
//
//		// ========== Matrix Management ==========
//
//		void IsometricView::updateViewMatrix()
//		{
//			float rad = glm::radians(config.angle);
//			float pitchRad = glm::radians(config.pitch);
//			float distance = 150.0f;
//
//			glm::vec3 pos = glm::vec3(
//				state.centerWorld.x + distance * cos(rad) * cos(pitchRad),
//				state.viewY + distance * sin(pitchRad),
//				state.centerWorld.y + distance * sin(rad) * cos(pitchRad)
//			);
//
//			state.viewMatrix = glm::lookAt(
//				pos,
//				glm::vec3(state.centerWorld.x, state.viewY, state.centerWorld.y),
//				glm::vec3(0, 1, 0)
//			);
//
//			state.viewDirty = false;
//		}
//
//		void IsometricView::updateProjMatrix()
//		{
//			float halfHeight = state.zoom;
//			float halfWidth = halfHeight * state.aspect;
//
//			// Store for frustum culling
//			config.orthoLeft = -halfWidth;
//			config.orthoRight = halfWidth;
//			config.orthoBottom = -halfHeight;
//			config.orthoTop = halfHeight;
//
//			state.projMatrix = glm::ortho(
//				-halfWidth, halfWidth,
//				-halfHeight, halfHeight,
//				config.nearPlane, config.farPlane
//			);
//
//			state.projDirty = false;
//		}
//
//		void IsometricView::setScreenSize(int width, int height)
//		{
//			if (state.viewDirty) updateViewMatrix();
//			if (state.projDirty) updateProjMatrix();
//
//			if (state.width != width || state.height != height)
//			{
//				state.width = width;
//				state.height = height;
//				state.aspect = static_cast<float>(width) / static_cast<float>(height);
//			}
//
//			state.viewDirty = true;
//			state.projDirty = true;
//		}
//
//		// ========== State Access ==========
//
//		AABB IsometricView::getVisibleBounds() const
//		{
//			float width = state.zoom;
//			float height = width / state.aspect;
//
//			return AABB(
//				glm::vec3(state.centerWorld.x - width * 0.5f, config.minWorldY, state.centerWorld.y - height * 0.5f),
//				glm::vec3(state.centerWorld.x + width * 0.5f, config.maxWorldY, state.centerWorld.y + height * 0.5f)
//			);
//		}
//
//		int IsometricView::getApproximateVisibleChunks() const
//		{
//			float distance = getRenderDistance();
//			int chunkRadius = static_cast<int>(std::ceil(distance / CHUNK_SIZE));
//			int verticalChunks = static_cast<int>(std::ceil((config.maxWorldY - config.minWorldY) / CHUNK_SIZE));
//
//			// Approximate diamond area
//			return chunkRadius * chunkRadius * 2 * verticalChunks;
//		}
//
//		// ========== Private Helper Methods ==========
//
//		void IsometricView::updateFrustum()
//		{
//			if (!frustumDirty) return;
//			if (state.viewDirty) updateViewMatrix();
//			if (state.projDirty) updateProjMatrix();
//
//			// Extract frustum planes from view-projection matrix
//			// Planes are in the form: Ax + By + Cz + D = 0
//
//			glm::mat4 viewProj = state.projMatrix * state.viewMatrix;
//
//			// Left plane
//			frustum.planes[0].normal.x = viewProj[0][3] + viewProj[0][0];
//			frustum.planes[0].normal.y = viewProj[1][3] + viewProj[1][0];
//			frustum.planes[0].normal.z = viewProj[2][3] + viewProj[2][0];
//			frustum.planes[0].distance = viewProj[3][3] + viewProj[3][0];
//
//			// Right plane
//			frustum.planes[1].normal.x = viewProj[0][3] - viewProj[0][0];
//			frustum.planes[1].normal.y = viewProj[1][3] - viewProj[1][0];
//			frustum.planes[1].normal.z = viewProj[2][3] - viewProj[2][0];
//			frustum.planes[1].distance = viewProj[3][3] - viewProj[3][0];
//
//			// Bottom plane
//			frustum.planes[2].normal.x = viewProj[0][3] + viewProj[0][1];
//			frustum.planes[2].normal.y = viewProj[1][3] + viewProj[1][1];
//			frustum.planes[2].normal.z = viewProj[2][3] + viewProj[2][1];
//			frustum.planes[2].distance = viewProj[3][3] + viewProj[3][1];
//
//			// Top plane
//			frustum.planes[3].normal.x = viewProj[0][3] - viewProj[0][1];
//			frustum.planes[3].normal.y = viewProj[1][3] - viewProj[1][1];
//			frustum.planes[3].normal.z = viewProj[2][3] - viewProj[2][1];
//			frustum.planes[3].distance = viewProj[3][3] - viewProj[3][1];
//
//			// Near plane
//			frustum.planes[4].normal.x = viewProj[0][3] + viewProj[0][2];
//			frustum.planes[4].normal.y = viewProj[1][3] + viewProj[1][2];
//			frustum.planes[4].normal.z = viewProj[2][3] + viewProj[2][2];
//			frustum.planes[4].distance = viewProj[3][3] + viewProj[3][2];
//
//			// Far plane
//			frustum.planes[5].normal.x = viewProj[0][3] - viewProj[0][2];
//			frustum.planes[5].normal.y = viewProj[1][3] - viewProj[1][2];
//			frustum.planes[5].normal.z = viewProj[2][3] - viewProj[2][2];
//			frustum.planes[5].distance = viewProj[3][3] - viewProj[3][2];
//
//			// Normalize planes
//			for (auto& plane : frustum.planes)
//			{
//				float length = glm::length(plane.normal);
//				if (length > 0.0f)
//				{
//					plane.normal /= length;
//					plane.distance /= length;
//				}
//			}
//
//			frustumDirty = false;
//		}
//
//		float IsometricView::diamondDistance(const ChunkPos& chunk) const
//		{
//			// Calculate diamond distance for isometric view
//			ChunkPos centerChunk = VoxelPos(
//				static_cast<int32_t>(state.centerWorld.x),
//				static_cast<int32_t>(state.viewY),
//				static_cast<int32_t>(state.centerWorld.y)
//			).toChunk();
//
//			int32_t dx = std::abs(chunk.x - centerChunk.x);
//			int32_t dz = std::abs(chunk.z - centerChunk.z);
//			int32_t dy = std::abs(chunk.y - centerChunk.y);
//
//			// Diamond distance emphasizes X and Z movement over Y for isometric view
//			// Scale by chunk size to get world units
//			return static_cast<float>((dx + dz) * CHUNK_SIZE + dy * CHUNK_SIZE * 0.3f);
//		}
//
//		// ============================================================================
//		// ZoomLevelManager Implementation
//		// ============================================================================
//
//		ZoomLevelManager::ZoomLevelManager()
//		{
//			// Default configuration will be set by createDefault()
//		}
//
//		void ZoomLevelManager::addLevel(const ZoomLevel& level)
//		{
//			levels.push_back(level);
//			// Sort levels by min zoom
//			std::sort(levels.begin(), levels.end(),
//					  [](const ZoomLevel& a, const ZoomLevel& b) {
//						  return a.minZoom < b.minZoom;
//					  });
//		}
//
//		const ZoomLevelManager::ZoomLevel& ZoomLevelManager::getLevel(float zoom) const
//		{
//			for (size_t i = 0; i < levels.size(); ++i)
//			{
//				if (zoom >= levels[i].minZoom && zoom <= levels[i].maxZoom)
//				{
//					currentLevel = static_cast<int>(i);
//					return levels[i];
//				}
//			}
//			// Return closest level if not found
//			currentLevel = static_cast<int>(levels.size() - 1);
//			return levels.back();
//		}
//
//		int ZoomLevelManager::getLevelIndex(float zoom) const
//		{
//			getLevel(zoom); // Updates currentLevel
//			return currentLevel;
//		}
//
//		int ZoomLevelManager::getChunkRadius(float zoom) const
//		{
//			return getLevel(zoom).chunkRadius;
//		}
//
//		int ZoomLevelManager::getVerticalChunks(float zoom) const
//		{
//			return getLevel(zoom).verticalChunks;
//		}
//
//		int ZoomLevelManager::getLODLevel(float zoom) const
//		{
//			return getLevel(zoom).lodLevel;
//		}
//
//		bool ZoomLevelManager::shouldUseRaymarching(float zoom) const
//		{
//			return getLevel(zoom).useRaymarching;
//		}
//
//		ZoomLevelManager ZoomLevelManager::createDefault()
//		{
//			ZoomLevelManager manager;
//
//			// High detail - close zoom
//			manager.addLevel({ 0.1f, 0.5f, 4, 3, 0, false, 1.0f });
//
//			// Medium detail
//			manager.addLevel({ 0.5f, 1.5f, 8, 4, 1, false, 0.8f });
//
//			// Low detail
//			manager.addLevel({ 1.5f, 3.0f, 16, 5, 2, false, 0.6f });
//
//			// Very low detail - far zoom
//			manager.addLevel({ 3.0f, 5.0f, 32, 6, 3, true, 0.4f });
//
//			return manager;
//		}
//
//		// ============================================================================
//		// IsometricCuller Implementation
//		// ============================================================================
//
//		void IsometricCuller::updateCache() const
//		{
//			if (cacheValid) return;
//
//			viewCenter = view->getCenter();
//			viewZoom = view->getZoom();
//			diamondRadius = view->getRenderDistance() / CHUNK_SIZE;
//			cacheValid = true;
//		}
//
//		bool IsometricCuller::isChunkVisible(const ChunkPos& chunk) const
//		{
//			updateCache();
//
//			ChunkPos centerChunk = VoxelPos(
//				static_cast<int32_t>(viewCenter.x),
//				static_cast<int32_t>(view->getViewY()),
//				static_cast<int32_t>(viewCenter.y)
//			).toChunk();
//
//			// Diamond distance check
//			int32_t dx = std::abs(chunk.x - centerChunk.x);
//			int32_t dz = std::abs(chunk.z - centerChunk.z);
//			int32_t dy = std::abs(chunk.y - centerChunk.y);
//
//			float distance = dx + dz + dy * 0.5f;
//			return distance <= diamondRadius;
//		}
//
//		std::vector<ChunkPos> IsometricCuller::getChunksInDiamond(const ChunkPos& center, int radius) const
//		{
//			std::vector<ChunkPos> chunks;
//
//			for (int32_t y = center.y - 2; y <= center.y + 2; ++y)
//			{
//				for (int32_t x = center.x - radius; x <= center.x + radius; ++x)
//				{
//					for (int32_t z = center.z - radius; z <= center.z + radius; ++z)
//					{
//						int32_t dx = std::abs(x - center.x);
//						int32_t dz = std::abs(z - center.z);
//
//						if (dx + dz <= radius)
//						{
//							chunks.emplace_back(x, y, z);
//						}
//					}
//				}
//			}
//
//			return chunks;
//		}
//
//		void IsometricCuller::sortByDistance(std::vector<ChunkPos>& chunks) const
//		{
//			updateCache();
//
//			ChunkPos centerChunk = VoxelPos(
//				static_cast<int32_t>(viewCenter.x),
//				static_cast<int32_t>(view->getViewY()),
//				static_cast<int32_t>(viewCenter.y)
//			).toChunk();
//
//			std::sort(chunks.begin(), chunks.end(),
//					  [&](const ChunkPos& a, const ChunkPos& b) {
//						  return a.manhattanDistance(centerChunk) < b.manhattanDistance(centerChunk);
//					  });
//		}
//
//		float IsometricCuller::getChunkPriority(const ChunkPos& chunk) const
//		{
//			updateCache();
//			
//			ChunkPos centerChunk = VoxelPos(
//				static_cast<int32_t>(viewCenter.x),
//				static_cast<int32_t>(view->getViewY()),
//				static_cast<int32_t>(viewCenter.y)
//			).toChunk();
//
//			// Lower values = higher priority
//			return static_cast<float>(chunk.manhattanDistance(centerChunk));
//		}
//
//	} // namespace Rendering
//
//} // namespace VoxelEngine