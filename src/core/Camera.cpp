#include "Camera.h"
#include <bx/math.h>
#include <iostream>

/**
 * Camera.cpp - Complete Implementation Pseudocode
 * 
 * ARCHITECTURE OVERVIEW:
 * - Orthographic isometric camera
 * - Fixed 45 degree angle, 30 degree pitch
 * - Screen-space projection for LOD
 * - Velocity tracking for predictive loading
 * 
 * CRITICAL FEATURES:
 * - projectAABBToScreen() - Foundation of LOD system
 * - Smooth movement
 * - Frustum generation
 */

namespace VoxelEngine
{

	namespace Core
	{

        //=============================================================================
        // ORTHO CAMERA IMPLEMENTATION
        //=============================================================================

        /**
         * Constructor
         * Initialize camera with default isometric view
         */
        OrthoCamera::OrthoCamera(const Config& cfg)
            : m_config(cfg)
        {
            // Initialize view state
            m_state.angle = 45.0f;          // Isometric angle
            m_state.pitch = 30.0f;          // Isometric pitch (locked)
            m_state.viewY = 0.0f;           // View height
            m_state.zoom = 1.0f;            // Default zoom
            m_state.targetPos = glm::vec2(0.0f, 0.0f);  // Looking at origin

            // Screen dimensions
            m_state.width = m_config.screenWidth;
            m_state.height = m_config.screenHeight;
            m_state.aspect = static_cast<float>(m_state.width) / static_cast<float>(m_state.height);

            // Initialize smooth targets
            m_targetSmooth = m_state.targetPos;
            m_targetZoom = m_state.zoom;
            m_targetY = m_state.viewY;

            // Mark matrices as dirty
            m_state.viewDirty = true;
            m_state.projDirty = true;
            m_frustumDirty = true;

            // Initialize velocity tracking
            m_lastPosition = getPosition();
            m_velocity = glm::vec3(0.0f);
            m_timeSinceLastUpdate = 0.0f;
        }

        //-----------------------------------------------------------------------------
        // VIEW CONTROL
        //-----------------------------------------------------------------------------

        /**
         * Set look-at target position
         */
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

        /**
         * Set view height (Y coordinate)
         */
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

        /**
         * Set zoom level
         */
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

        /**
         * Adjust zoom by multiplicative factor
         */
        void OrthoCamera::zoom(float delta)
        {
            float newZoom = m_state.zoom * delta;
            setZoom(newZoom);
        }

        /**
         * Pan camera in world space
         * 
         * Takes into account current rotation angle
         */
        void OrthoCamera::pan(float dx, float dz)
        {
            // Convert movement to camera-relative coordinates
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

        /**
         * Pan camera based on screen-space mouse delta
         * 
         * ALGORITHM:
         * 1. Convert pixel delta to world units based on zoom
         * 2. Account for orthographic projection
         * 3. Apply camera rotation
         */
        void OrthoCamera::panScreen(float dx, float dy)
        {
            // Convert screen delta to world delta at current zoom
            // Higher zoom = more zoomed in = smaller world movement per pixel
            float worldScale = m_state.zoom / m_state.width;

            // Account for isometric view
            // At 45 degree rotation, we need to transform screen coords to world coords
            float cosYaw = bx::cos(bx::toRad(m_state.angle));
            float sinYaw = bx::sin(bx::toRad(m_state.angle));

            float worldDX = (dx * cosYaw - dy * sinYaw) * worldScale;
            float worldDZ = (dx * sinYaw + dy * cosYaw) * worldScale;

            pan(worldDX, worldDZ);
        }

        /**
         * Rotate camera in 90 degree increments
         * 
         * @param steps Number of 90 degree rotations (positive = clockwise
         */
        void OrthoCamera::rotate(int steps)
        {
            m_state.angle += static_cast<float>(steps) * 90.0f;

            // Normalize to [0, 360]
            m_state.angle = fmod(m_state.angle, 360.0f);
            if (m_state.angle < 0)
            {
                m_state.angle += 360.0f;
            }
            
            m_state.viewDirty = true;
            m_frustumDirty = true;
        }

        /**
         * Update camera state
         * 
         * Handles:
         * - Smooth interpolation (if enabled)
         * - Velocity tracking
         * - Matrix updates
         */
        void OrthoCamera::update(float deltaTime)
        {
            // Apply smooth interpolation to targets
            if (m_smoothingEnabled)
            {
                applySmoothingToTarget(deltaTime);
                applySmoothingToZoom(deltaTime);
            }

            // Update velocity for predictive loading
            updateVelocity(deltaTime);
        }

        //-----------------------------------------------------------------------------
        // MATRIX GENERATION
        //-----------------------------------------------------------------------------

        /**
         * Get view matrix
         * Rebuilds if dirty
         */
        glm::mat4 OrthoCamera::getViewMatrix()
        {
            if (m_state.viewDirty)
            {
                updateViewMatrix();
            }

            return m_state.viewMatrix;
        }

        /**
         * Get projection matrix
         * Rebuilds if dirty
         */
        glm::mat4 OrthoCamera::getProjMatrix()
        {
            if (m_state.projDirty)
            {
                updateProjMatrix();
            }

            return m_state.projMatrix;
        }

        /**
         * Build view matrix
         * 
         * ALGORITHM:
         * 1. Calculate camera position from target + angle + distance
         * 2. Create look-at matrix
         */
        void OrthoCamera::updateViewMatrix()
        {
            // Calculate camera position
            // Camera orbits around target at fixed distance
            float rad = bx::toRad(m_state.angle);
            float pitchRad = bx::toRad(m_state.pitch);
            float distance = 250.0f;  // Fixed orbit distance

            glm::vec3 cameraPos;
            cameraPos.x = m_state.targetPos.x + distance * cos(rad) * cos(pitchRad);
            cameraPos.y = m_state.viewY + distance * sin(pitchRad);
            cameraPos.z = m_state.targetPos.y + distance * sin(rad) * cos(pitchRad);

            glm::vec3 target(m_state.targetPos.x, m_state.viewY, m_state.targetPos.y);
            glm::vec3 up(0.0f, 1.0f, 0.0f);

            // Build look-at matrix
            m_state.viewMatrix = glm::lookAt(cameraPos, target, up);
            m_state.viewDirty = false;
        }

        /**
         * Build projection matrix
         * 
         * ALGORITHM:
         * 1. Calculate orthographic bounds based on zoom
         * 2. Create orthographic projection matrix
         */
        void OrthoCamera::updateProjMatrix()
        {
            // Calculate orthographic bounds
            // Zoom affects the size of the viewing volume
            float halfHeight = 500.0f / m_state.zoom;
            float halfWidth = halfHeight * m_state.aspect;

            // Create orthographic projection
            m_state.projMatrix = glm::ortho(
                -halfWidth, halfWidth,      // Left, right
                -halfHeight, halfHeight,    // Bottom, top
                m_config.nearPlane,         // Near
                m_config.farPlane           // Far
            );

            m_state.projDirty = false;
        }

        /**
         * Update frustum from view-projection matrix
         */
        void OrthoCamera::updateFrustum()
        {
            if (m_state.viewDirty) updateViewMatrix();
            if (m_state.projDirty) updateProjMatrix();

            glm::mat4 viewProj = m_state.projMatrix * m_state.viewMatrix;
            m_frustum.setFromMatrix(viewProj);
            m_frustumDirty = false;
        }

        //-----------------------------------------------------------------------------
        // SCREEN-SPACE PROJECTION (CRITICAL FOR LOD)
        //-----------------------------------------------------------------------------

        /**
         * Project AABB to screen space
         * 
         * CRITICAL OPERATION - Foundation of entire LOD system
         * 
         * ALGORITHM:
         * 1. Get 8 corners of AABB
         * 2. Perspective divide to get NDC coordinates [-1, 1]
         * 3. Transform each corner by view-projection matrix
         * 4. Find bounding rectangle in NDC space
         * 5. Convert NDC dimensions to pixel dimensions
         * 
         * PERFORMANCE: O(1) - just 8 matrix multiplications
         * 
         * USAGE:
         *   auto proj = camera.projectAABBToScreen(nodeBounds)
         *   if (proj.maxExtentPixels < nodeSizeInWorldUnits) {
         *       useCliffNotes();  // Far away, low detail
         *   } else {
         *       useFullDetail();  // Close up, high detail
         *   }
         */
        ScreenProjection OrthoCamera::projectAABBToScreen(const AABB& bounds) const
        {
            ScreenProjection result;

            // STEP 1: Get view-projection matrix
            glm::mat4 view = m_state.viewMatrix;
            glm::mat4 proj = m_state.projMatrix;
            glm::mat4 viewProj = proj * view;

            // STEP 2: Project all corners and find bounding rectangle
            float minX = FLT_MAX, maxX = -FLT_MAX;
            float minY = FLT_MAX, maxY = -FLT_MAX;
            bool anyVisible = false;

            for (const auto& corner : bounds.getCorners())
            {
                // STEP 3: Transform each corner by view-projection matrix
                glm::vec4 clip = viewProj * glm::vec4(corner, 1.0f);

                // Check if point is in front of camera
                // For orthographic projection, w is always 1, but check anyway
                if (clip.w > 0.0f)
                {
                    anyVisible = true;

                    // Perspective divide to get NDC coordinates
                    // For orthographic, this is essentially a no-op (w=1)
                    // but we do it for consistency with perspective cameras
                    glm::vec3 ndc = glm::vec3(clip) / clip.w;

                    // Clamp to valid NDC range [-1, 1]
                    // This handles cases where AABB extends beyond view
                    ndc.x = glm::clamp(ndc.x, -1.0f, 1.0f);
                    ndc.y = glm::clamp(ndc.y, -1.0f, 1.0f);

                    // Track bounding rectangle in NDC space
                    minX = std::min(minX, ndc.x);
                    maxX = std::max(maxX, ndc.x);
                    minY = std::min(minY, ndc.y);
                    maxY = std::max(maxY, ndc.y);
                }
            }

            // STEP 4: Handle edge cases
            if (!anyVisible)
            {
                // All corners behind camera - box is behind us
                result.minX = result.maxX = 0.0f;
                result.minY = result.maxY = 0.0f;
                result.widthPixels = 0.0f;
                result.heightPixels = 0.0f;
                result.maxExtentPixels = 0.0f;
                return result;
            }

            // STEP 5: Convert NDC to pixel dimensions
            // NDC space: [-1, 1] maps to [0, screenWidth/Height]
            //
            // Example:
            //   minX = -0.5, maxX = 0.5 in NDC
            //   screenWidth = 1920
            //   widthPixels = (0.5 - (-0.5)) * 0.5 * 1920 = 1.0 * 960 = 960 pixels

            result.minX = minX;
            result.maxX = maxX;
            result.minY = minY;
            result.maxY = maxY;

            result.widthPixels = (maxX - minX) * 0.5f * m_state.width;
            result.heightPixels = (maxY - minY) * 0.5f * m_state.height;

            // For LOD decision, we care about the largest dimension
            result.maxExtentPixels = std::max(result.widthPixels, result.heightPixels);

            return result;
        }

        //-----------------------------------------------------------------------------
        // SCREEN-TO-WORLD CONVERSION
        //-----------------------------------------------------------------------------

        /**
         * Convert screen coordinates to world position
         * 
         * ALGORITHM:
         * 1. Convert screen pixels to NDC [-1, 1]
         * 2. Create ray from near to far plane in NDC
         * 3. Transform ray to world space
         * 4. Intersect with horizontal plane at viewY
         */
        glm::vec3 OrthoCamera::screenToWorld(float mouseX, float mouseY)
        {
            if (m_state.viewDirty) updateViewMatrix();
            if (m_state.projDirty) updateProjMatrix();

            // STEP 1: Screen to NDC
            float ndcX = (2.0f * mouseX) / m_state.width - 1.0f;
            float ndcY = 1.0f - (2.0f * mouseY) / m_state.height;

            // STEP 2: NDC to world
            // For orthographic, we can intersect with Y plane directly
            glm::vec4 nearPoint(ndcX, ndcY, -1.0f, 1.0f);
            glm::vec4 farPoint(ndcX, ndcY, 1.0f, 1.0f);

            glm::mat4 invViewProj = inverse(m_state.projMatrix * m_state.viewMatrix);

            glm::vec4 nearWorld = invViewProj * nearPoint;
            glm::vec4 farWorld = invViewProj * farPoint;

            // For orthographic, w should be 1, but divide anyway
            nearWorld /= nearWorld.w;
            farWorld /= farWorld.w;

            // STEP 3: Find intersection with plane at viewY
            float t = (m_state.viewY - nearWorld.y) / (farWorld.y - nearWorld.y);

            glm::vec3 worldPos;
            worldPos.x = nearWorld.x + t * (farWorld.x - nearWorld.x);
            worldPos.y = m_state.viewY;
            worldPos.z = nearWorld.z + t * (farWorld.z - nearWorld.z);

            return worldPos;
        }

        /**
         * Create ray from screen point
         * Used for raycasting
         */
        Ray OrthoCamera::screenPointToRay(float mouseX, float mouseY)
        {
            glm::vec3 worldPos = screenToWorld(mouseX, mouseY);

            // For orthographic camera, rays are parallel
            // Direction is always camera forward
            glm::vec3 target(m_state.targetPos.x, m_state.viewY, m_state.targetPos.y);
            glm::vec3 cameraPos = getPosition();
            glm::vec3 direction = glm::normalize(target - cameraPos);

            return Ray(worldPos, direction);
        }

        //-----------------------------------------------------------------------------
        // CULLING TESTS
        //-----------------------------------------------------------------------------

        /**
         * Test if point is in frustum
         */
        bool OrthoCamera::isPointInFrustum(const glm::vec3& point) const
        {
            if (m_frustumDirty)
            {
                const_cast<OrthoCamera*>(this)->updateFrustum();
            }

            return m_frustum.containsPoint(point);
        }

        /**
         * Test if AABB is in frustum
         */
        bool OrthoCamera::isBoxInFrustum(const AABB& box) const
        {
            if (m_frustumDirty)
            {
                const_cast<OrthoCamera*>(this)->updateFrustum();
            }

            return m_frustum.containsAABB(box) != Frustum::OUTSIDE;
        }

        /**
         * Test if sphere is in frustum
         */
        bool OrthoCamera::isSphereInFrustum(const glm::vec3& center, float radius) const
        {
            if (m_frustumDirty)
            {
                const_cast<OrthoCamera*>(this)->updateFrustum();
            }

            return m_frustum.containsSphere(center, radius) != Frustum::OUTSIDE;
        }

        //-----------------------------------------------------------------------------
        // CAMERA STATE
        //-----------------------------------------------------------------------------

        /**
         * Get camera world position
         */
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

        /**
         * Update screen size
         * Called on window resize
         */
        void OrthoCamera::setScreenSize(int width, int height)
        {
            if (m_state.width != width || m_state.height != height)
            {
                m_state.width = width;
                m_state.height = height;
                m_state.aspect = static_cast<float>(width) / static_cast<float>(height);

                m_state.viewDirty = true;
                m_state.projDirty = true;
                m_frustumDirty = true;
            }
        }

        //-----------------------------------------------------------------------------
        // SMOOTHING & VELOCITY
        //-----------------------------------------------------------------------------

        /**
         * Apply smooth interpolation to target position
         */
        void OrthoCamera::applySmoothingToTarget(float deltaTime)
        {
            // Exponential smoothing for target position
            glm::vec2 diff = m_targetSmooth - m_state.targetPos;
            float distSq = glm::dot(diff, diff);

            if (distSq > 0.001f)
            {
                // Interpolate towards target
                float factor = glm::clamp(m_smoothingFactor * deltaTime * 60.0f, 0.0f, 1.0f);
                m_state.targetPos += diff * factor;
                m_state.viewDirty = true;
            }
            else
            {
                // Close enough, snap to target
                m_state.targetPos = m_targetSmooth;
            }

            // Same for height
            float yDiff = m_targetY - m_state.viewY;
            if (bx::abs(yDiff) > 0.001f)
            {
                float factor = glm::clamp(m_smoothingFactor * deltaTime * 60.0f, 0.0f, 1.0f);
                m_state.viewY += yDiff * factor;
                m_state.viewDirty = true;
            }
            else
            {
                m_state.viewY = m_targetY;
            }
        }

        /**
         * Apply smooth interpolation to zoom
         */
        void OrthoCamera::applySmoothingToZoom(float deltaTime)
        {
            float diff = m_targetZoom - m_state.zoom;

            if (bx::abs(diff) > 0.001f)
            {
                float factor = glm::clamp(m_smoothingFactor * deltaTime * 60.0f, 0.0f, 1.0f);
                m_state.zoom += diff * factor;
                m_state.projDirty = true;
            }
            else
            {
                m_state.zoom = m_targetZoom;
            }
        }

        /**
         * Update velocity tracking for predictive loading
         * 
         * CRITICAL: Must return UNSMOOTHED velocity
         * Smoothing is only for visual interpolation
         * Predictive loading needs actual instantaneous velocity
         */
        void OrthoCamera::updateVelocity(float deltaTime)
        {
            if (deltaTime <= 0.0f) return;

            m_timeSinceLastUpdate += deltaTime;

            // Calculate current position
            glm::vec3 currentPos = getPosition();

            // Calculate instantaneous velocity
            glm::vec3 displacement = currentPos - m_lastPosition;
            glm::vec3 instantVelocity = displacement / deltaTime;

            // Exponential smoothing to reduce jitter
            // But keep smoothing factor low so we respond quickly
            const float velocitySmoothFactor = 0.3f;
            m_velocity = glm::mix(m_velocity, instantVelocity, velocitySmoothFactor);

            // Update last position
            m_lastPosition = currentPos;
        }

        //=============================================================================
        // USAGE EXAMPLES
        //=============================================================================

        /**
         * EXAMPLE 1: LOD Decision Using Screen Projection
         * 
         * CacheNode has bounds (100x100x100) centered at origin
         * Camera is at distance 500 with zoom 1.0
         * Screen is 1920x1080
         * 
         * CODE:
         *   auto proj = camera.projectAABBToScreen(nodeBounds);
         *   float longestEdge = nodeBounds.getLongestEdge(); // 100
         * 
         *   if (proj.maxExtentPixels < longestEdge) {
         *       // e.g., 50 pixels < 100 units
         *       useCliffNotes();
         *   } else {
         *       // e.g., 500 pixels > 100 units
         *       useFullDetail();
         *   }
         * 
         * REASONING:
         * - Node is 100 units wide in world space
         * - Projects to 50 pixels on screen
         * - 50 < 100, so cliff notes are sufficient
         * - Each voxel would be < 1 pixel, waste to show full detail
         * 
         * EXAMPLE 2: Camera Moves Closer
         * 
         * Camera moves to distance 100, same node
         * Now projects to 800 pixels
         * 800 > 100, so need full detail
         * Voxels are now clearly visible, need pixel accuracy
         */

	} // namespace Core

} // namespace VoxelEngine