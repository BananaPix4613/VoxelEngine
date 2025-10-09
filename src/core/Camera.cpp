#include "Camera.h"
#include <bx/math.h>
#include <iostream>
#include <cmath>
#include <glm/gtc/type_ptr.hpp>

namespace VoxelEngine
{

	namespace Core
	{

        OrthoCamera::OrthoCamera(const Config& cfg)
            : m_config(cfg)
        {
            // Initialize view state
            m_state.angle = 45.0f;
            m_state.pitch = 30.0f;
            m_state.viewY = 0.0f;
            m_state.zoom = 1.0f;
            m_state.targetPos = glm::vec2(0.0f, 0.0f);
            m_state.width = m_config.screenWidth;
            m_state.height = m_config.screenHeight;
            m_state.aspect = static_cast<float>(m_state.width) / static_cast<float>(m_state.height);

            // Initialize targets for smooth movement
            m_targetSmooth = m_state.targetPos;
            m_targetZoom = m_state.zoom;
            m_targetY = m_state.viewY;
        }

        void OrthoCamera::setTarget(const glm::vec2& targetPos)
        {
            m_targetSmooth = targetPos;
            if (!m_smoothingEnabled)
            {
                m_state.targetPos = m_targetSmooth;
            }

            m_state.viewDirty = true;
            m_frustumDirty = true;
        }

        void OrthoCamera::setViewY(float y)
        {
            m_targetY = bx::clamp(y, m_config.minWorldY, m_config.maxWorldY);
            if (!m_smoothingEnabled)
            {
                m_state.viewY = m_targetY;
            }

            m_state.viewDirty = true;
            m_frustumDirty = true;
        }

        void OrthoCamera::setZoom(float zoom)
        {
            m_targetZoom = bx::clamp(zoom, m_config.minZoom, m_config.maxZoom);
            if (!m_smoothingEnabled)
            {
                m_state.zoom = m_targetZoom;
            }

            m_state.projDirty = true;
            m_frustumDirty = true;
        }

        void OrthoCamera::zoom(float delta)
        {
            m_targetZoom = bx::clamp(m_state.zoom * delta, m_config.minZoom, m_config.maxZoom);
            if (!m_smoothingEnabled)
            {
                m_state.zoom = m_targetZoom;
            }

            m_state.projDirty = true;
            m_frustumDirty = true;
        }

        void OrthoCamera::pan(float dx, float dz)
        {
            // Pan relative to camera rotation
            float rad = bx::toRad(m_state.angle);
            m_targetSmooth.x += dx * cos(rad) - dz * sin(rad);
            m_targetSmooth.y += dx * sin(rad) + dz * cos(rad);
            if (!m_smoothingEnabled)
            {
                m_state.targetPos = m_targetSmooth;
            }

            m_state.viewDirty = true;
            m_frustumDirty = true;
        }

        void OrthoCamera::panScreen(float dx, float dy)
        {
            // Convert screen delta to world delta at current zoom
            float worldScale = m_state.zoom / m_state.width;

            // Account for orthographic projection
            float cosYaw = bx::cos(-45.0f);
            float sinYaw = bx::sin(-45.0f);

            float worldDX = (dx * cosYaw - dy * sinYaw) * worldScale;
            float worldDZ = (dx * sinYaw + dy * cosYaw) * worldScale;

            pan(worldDX, worldDZ);
        }

        void OrthoCamera::rotate(int steps)
        {
            m_state.angle += static_cast<float>(steps) * 90.0f;
            m_state.angle = fmod(m_state.angle, 360.0f);
            if (m_state.angle < 0) m_state.angle += 360.0f;
            
            m_state.viewDirty = true;
            m_frustumDirty = true;
        }

        void OrthoCamera::update(float deltaTime)
        {
            if (m_smoothingEnabled)
            {
                // Smooth movement
                applySmoothingToTarget(deltaTime);

                // Smooth zoom
                applySmoothingToZoom(deltaTime);
            }
        }

        glm::mat4 OrthoCamera::getViewMatrix()
        {
            if (m_state.viewDirty) updateViewMatrix();

            glm::mat4 outMatrix;
            memcpy(glm::value_ptr(outMatrix), glm::value_ptr(m_state.viewMatrix), sizeof(float) * 16);
            return outMatrix;
        }

        glm::mat4 OrthoCamera::getProjMatrix()
        {
            if (m_state.projDirty) updateProjMatrix();
            if (m_frustumDirty) updateFrustum();

            glm::mat4 outMatrix;
            memcpy(glm::value_ptr(outMatrix), glm::value_ptr(m_state.projMatrix), sizeof(float) * 16);
            return outMatrix;
        }

        void OrthoCamera::getVisibleChunkRange(ChunkPos& minChunk, ChunkPos& maxChunk) const
        {
            ChunkPos centerChunk = VoxelPos(
                static_cast<int32_t>(m_state.targetPos.x),
                static_cast<int32_t>(m_state.viewY),
                static_cast<int32_t>(m_state.targetPos.y)
            ).toChunk();

            minChunk.pos = {
                centerChunk.pos.x - m_config.renderDistance,
                std::max(centerChunk.pos.y - 2, static_cast<int32_t>(m_config.minWorldY / CHUNK_SIZE)),
                centerChunk.pos.z - m_config.renderDistance };

            maxChunk.pos = {
                centerChunk.pos.x + m_config.renderDistance,
                std::min(centerChunk.pos.y + 2, static_cast<int32_t>(m_config.maxWorldY / CHUNK_SIZE)),
                centerChunk.pos.z + m_config.renderDistance };
        }

        std::vector<ChunkPos> OrthoCamera::getVisibleChunks() const
        {
            std::vector<ChunkPos> chunks;
            ChunkPos minChunk, maxChunk;
            getVisibleChunkRange(minChunk, maxChunk);

            for (int32_t y = minChunk.pos.y; y <= maxChunk.pos.y; ++y)
            {
                for (int32_t x = minChunk.pos.x; x <= maxChunk.pos.x; ++x)
                {
                    for (int32_t z = minChunk.pos.z; z <= maxChunk.pos.z; ++z)
                    {
                        ChunkPos chunk(x, y, z);
                        if (!isPointInFrustum(chunk.pos))
                        {
                            continue;
                        }

                        AABB chunkBounds(chunk.toWorld().pos, chunk.toWorld().pos + CHUNK_SIZE);
                        if (isBoxInFrustum(chunkBounds))
                        {
                            chunks.push_back(chunk);
                        }
                    }
                }
            }

            return chunks;
        }

        glm::vec3 OrthoCamera::getPosition() const
        {
            float rad = bx::toRad(m_state.angle);
            float pitchRad = bx::toRad(m_state.pitch);
            float distance = 250.0f;

            glm::vec3 pos;
            pos.x = m_state.targetPos.x + distance * cos(rad) * cos(pitchRad);
            pos.y = m_state.viewY + distance * sin(pitchRad);
            pos.z = m_state.targetPos.y + distance * sin(rad) * cos(pitchRad);

            return pos;
        }

        void OrthoCamera::setScreenSize(int width, int height)
        {
            if (m_state.width != width || m_state.height != height)
            {
                m_state.width = width;
                m_state.height = height;
                m_state.aspect = static_cast<float>(width) / static_cast<float>(height);
            }

            m_state.viewDirty = true;
            m_state.projDirty = true;
        }

        bool OrthoCamera::isPointInFrustum(const glm::vec3& point) const
        {
            return m_frustum.containsPoint(point);
        }

        bool OrthoCamera::isBoxInFrustum(const AABB& box) const
        {
            return m_frustum.containsAABB(box) > Frustum::FrustumIntersection::OUTSIDE;
        }

        bool OrthoCamera::isSphereInFrustum(const glm::vec3& center, float radius) const
        {
            return m_frustum.containsSphere(center, radius) > Frustum::FrustumIntersection::OUTSIDE;
        }

        glm::vec3 OrthoCamera::screenToWorld(float mouseX, float mouseY)
        {
            if (m_state.viewDirty) updateViewMatrix();
            if (m_state.projDirty) updateProjMatrix();

            float ndcX = mouseX * 2.0f - 1.0f;
            float ndcY = -(mouseY * 2.0f - 1.0f);

            glm::vec4 ndcPos(ndcX, ndcY, 0.0f, 1.0f);
            glm::mat4 invViewProj = inverse(m_state.projMatrix * m_state.viewMatrix);
            glm::vec4 worldPos = invViewProj * ndcPos;
            if (worldPos.w != 0.0f)
            {
                worldPos /= worldPos.w;
            }

            return glm::vec3(worldPos.x, worldPos.y, worldPos.z);
        }

        void OrthoCamera::updateViewMatrix()
        {
            glm::vec3 pos = getPosition();
            bx::mtxLookAt(glm::value_ptr(m_state.viewMatrix),
                          bx::Vec3(pos.x, pos.y, pos.z),
                          bx::Vec3(m_state.targetPos.x,
                                   m_state.viewY,
                                   m_state.targetPos.y),
                          bx::Vec3(0, 1, 0));

            m_state.viewDirty = false;
        }

        void OrthoCamera::updateProjMatrix()
        {
            float halfHeight = m_state.zoom;
            float halfWidth = halfHeight * m_state.aspect;

            // Store for frustum culling
            m_config.orthoLeft = -halfWidth;
            m_config.orthoRight = halfWidth;
            m_config.orthoBottom = -halfHeight;
            m_config.orthoTop = halfHeight;

            m_state.projMatrix = glm::ortho(
                -halfWidth, halfWidth,
                -halfHeight, halfHeight,
                m_config.nearPlane,
                m_config.farPlane
            );

            m_state.projDirty = false;
        }

        void OrthoCamera::updateFrustum()
        {
            if (m_state.viewDirty) updateViewMatrix();
            if (m_state.projDirty) updateProjMatrix();

            // For orthographic projection, frustum plane calculation is simple
            glm::mat4 viewProj = m_state.projMatrix * m_state.viewMatrix;
            m_frustum.setFromMatrix(viewProj);

            m_frustumDirty = false;
        }

        float OrthoCamera::diamondDistance(const ChunkPos& chunk) const
        {
            ChunkPos centerChunk = VoxelPos(
                static_cast<int32_t>(m_state.targetPos.x),
                static_cast<int32_t>(m_state.viewY),
                static_cast<int32_t>(m_state.targetPos.y)
            ).toChunk();

            int32_t dx = std::abs(chunk.pos.x - centerChunk.pos.x);
            int32_t dz = std::abs(chunk.pos.z - centerChunk.pos.z);
            int32_t dy = std::abs(chunk.pos.y - centerChunk.pos.y);

            // Diamond distance emphasizes X and Z movement over Y for isometric view
            // Scale by chunk size to get world units
            return static_cast<float>((dx + dz) * CHUNK_SIZE + dy * CHUNK_SIZE * 0.3f);
        }

        void OrthoCamera::applySmoothingToTarget(float deltaTime)
        {
            glm::vec2 diff = m_targetSmooth - m_state.targetPos;
            if (std::powf((float)diff.length(), 2) > 0.001f)
            {
                m_state.targetPos += diff * (m_smoothingFactor * deltaTime);
            }
            else
            {
                m_state.targetPos = m_targetSmooth;
            }

            float yDiff = m_targetY - m_state.viewY;
            if (bx::abs(yDiff) > 0.001f)
            {
                m_state.viewY += yDiff * (m_smoothingFactor * deltaTime);
            }
            else
            {
                m_state.viewY = m_targetY;
            }
        }

        void OrthoCamera::applySmoothingToZoom(float deltaTime)
        {
            float diff = m_targetZoom - m_state.zoom;
            if (bx::abs(diff) > 0.001f)
            {
                m_state.zoom += diff * (m_smoothingFactor * deltaTime);
            }
            else
            {
                m_state.zoom = m_targetZoom;
            }
        }

	} // namespace Core

} // namespace VoxelEngine