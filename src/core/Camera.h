#pragma once
#include "EngineMath.h"
#include <bgfx/bgfx.h>
#include <bx/math.h>

/**
 * Camera.h
 * 
 * ORTHOGRAPHIC ISOMETRIC CAMERA
 * 
 * Purpose: Provide view/projection matrices and screen-space calculations
 * for the isometric voxel renderer.
 * 
 * Key Features:
 * - Orthographic projection (no perspective distortion)
 * - Fixed 45 degree isometric angle
 * - Smooth zoom and pan
 * - Screen-space projection helpers for LOD systems
 * 
 * Pipeline Integration:
 * 1. Application updates camera from input
 * 2. Camera generates view/projection matrices
 * 3. Renderer uses matrices for GPU
 * 4. FastVoxelStorage uses frustum + screen projection for LOD decisions
 */

namespace VoxelEngine
{

    namespace Core
    {

        //=============================================================================
        // SCREEN PROJECTION RESULT
        //=============================================================================

        /**
         * Result of projecting AABB to screen space
         * 
         * Used by: CacheNode::shouldUseCliffNotes() for LOD decision
         * 
         * CRITICAL for "longest edge projected on screen > region resolution" rule
         */
        struct ScreenProjection
        {
            // Bounding rectangle in NDC space [-1, 1]
            float minX, maxX;
            float minY, maxY;

            // Dimensions in pixels
            float widthPixels;
            float heightPixels;

            // Convenience: Largest screen dimension
            float maxExtentPixels;

            /**
             * Check if projection is valid (not behind camera)
             */
            bool isValid() const
            {
                return widthPixels > 0.0f && heightPixels > 0.0f;
            }
        };

        //=============================================================================
        // ORTHOGRAPHIC CAMERA
        //=============================================================================

        class OrthoCamera
        {
        public:
            //=====================================================================
            // CONFIGURATION
            //=====================================================================

            struct Config
            {
                // Orthographic projection bounds
                float orthoLeft = -1000.0f;
                float orthoRight = 1000.0f;
                float orthoBottom = -1000.0f;
                float orthoTop = 1000.0f;
                float nearPlane = -1000.0f;
                float farPlane = 1000.0f;

                // Zoom settings
                float minZoom = 0.1f;       // Far out bird's eye
                float maxZoom = 5.0f;       // Close detail view
                float zoomSpeed = 0.1f;     // Zoom change per scroll unit

                // View constraints
                float minWorldY = -256.0f;  // Lowest viewable Y
                float maxWorldY = 512.0f;   // Highest viewable Y

                // Screen settings
                int screenWidth = 1920;
                int screenHeight = 1080;
            };

            //=====================================================================
            // VIEW STATE
            //=====================================================================

            struct ViewState
            {
                float angle;          // Horizontal rotation (0-360 degrees)
                float pitch;          // Vertical angle (locked at 30 degrees for isometric)
                float viewY;          // Height of viewpoint
                float zoom;           // Orthographic scale factor
                glm::vec2 targetPos;  // Look-at target in world XZ

                // Cached matrices
                glm::mat4 viewMatrix;
                glm::mat4 projMatrix;
                bool viewDirty = true;
                bool projDirty = true;

                // Viewport info
                int width;
                int height;
                float aspect;
            };

        private:
            Config m_config;
            ViewState m_state;

            // Frustum for culling
            Frustum m_frustum;
            bool m_frustumDirty = true;

            // Smooth movement (optional)
            glm::vec2 m_targetSmooth;
            float m_targetZoom;
            float m_targetY;
            bool m_smoothingEnabled = false;
            float m_smoothingFactor = 0.15f;

            // Velocity tracking for predictive loading
            glm::vec3 m_lastPosition;
            glm::vec3 m_velocity;
            float m_timeSinceLastUpdate = 0.0f;

        public:
            OrthoCamera(const Config& cfg = Config());

            //=====================================================================
            // VIEW CONTROL
            //=====================================================================

            /**
             * Set look-at target in world XZ plane
             * Camera orbits around this point
             */
            void setTarget(const glm::vec2& targetPos);

            /**
             * Set camera height (Y coordinate)
             */
            void setViewY(float y);

            /**
             * Set zoom level (1.0 = default)
             * Lower = zoomed out, Higher = zoomed in
             */
            void setZoom(float zoom);

            /**
             * Adjust zoom by multiplicative factor
             * Example: zoom(1.1f) = 10% zoom in
             */
            void zoom(float delta);

            /**
             * Pan camera in world space
             * @param dx Movement along camera's right axis
             * @param dz Movement along camera's forward axis
             */
            void pan(float dx, float dz);

            /**
             * Pan camera based on screen-space mouse delta
             * Converts screen pixels to world units at current zoom
             */
            void panScreen(float dx, float dy);

            /**
             * Rotate camera in 90 degree increments
             * @param steps Number of 90 degree rotations (negative = counterclockwise)
             */
            void rotate(int steps);

            /**
             * Update camera state
             * Handles smooth interpolation if enabled
             * 
             * @param deltaTime Time since last update in seconds
             * 
             * Called by: VoxelApplication::Update()
             */
            void update(float deltaTime);
            
            //=====================================================================
            // MATRIX ACCESSORS
            //=====================================================================
            
            /**
             * Get view matrix (world -> camera space)
             * Rebuilds if dirty
             */
            glm::mat4 getViewMatrix();

            /**
             * Get projection matrix (camera -> clip space)
             * Rebuilds if dirty
             */
            glm::mat4 getProjMatrix();

            /**
             * Get combined view-projection matrix
             */
            glm::mat4 getViewProjMatrix()
            {
                return getProjMatrix() * getViewMatrix();
            }

            //=====================================================================
            // FRUSTUM & CULLING
            //=====================================================================

            /**
             * Get current view frustum
             * Used by: FastVoxelStorage for octree culling
             */
            const Frustum& getFrustum() const { return m_frustum; }

            /**
             * Test if point is visible
             */
            bool isPointInFrustum(const glm::vec3& point) const;

            /**
             * Test if AABB is visible
             * Returns: OUTSIDE, INTERSECT, or INSIDE
             */
            bool isBoxInFrustum(const AABB& box) const;

            /**
             * Test if sphere is visible
             */
            bool isSphereInFrustum(const glm::vec3& center, float radius) const;

            //=====================================================================
            // SCREEN-SPACE PROJECTION (Critical for LOD)
            //=====================================================================

            /**
             * Project AABB to screen space
             * 
             * CRITICAL OPERATION for LOD system
             * 
             * Algorithm:
             * 1. Get 8 corners of AABB
             * 2. Transform each corner by view-projection matrix
             * 3. Perspective divide (though this is orthographic)
             * 4. Find min/max in NDC space [-1, 1]
             * 5. Convert NDC -> pixel dimensions
             * 
             * Used by: CacheNode::shouldUseCliffNotes()
             * Decision: if (maxExtentPixels > nodeResolution) use detailed geometry
             * 
             * @param bounds AABB to project
             * @return ScreenProjection with pixel dimensions
             */
            ScreenProjection projectAABBToScreen(const AABB& bounds) const;

            //=====================================================================
            // SCREEN-TO-WORLD CONVERSION
            //=====================================================================

            /**
             * Convert screen coordinates to world position
             * 
             * @param mouseX Screen X coordinate
             * @param mouseY Screen Y coordinate
             * @return World position at current view height
             */
            glm::vec3 screenToWorld(float mouseX, float mouseY);

            /**
             * Create ray from screen coordinates
             * Used for mouse picking
             */
            Ray screenPointToRay(float mouseX, float mouseY);

            //=====================================================================
            // VELOCITY TRACKING (For Predictive Loading)
            //=====================================================================

            /**
             * Get camera velocity in world units per second
             * 
             * IMPORTANT: Returns unsmoothed velocity for predictive loading
             * Smoothing is only for visual interpolation, not for physics
             * 
             * Used by: RenderPipeline to predict future camera positions
             */
            glm::vec3 getVelocity() const { return m_velocity; }

            /**
             * Get camera position in world space
             */
            glm::vec3 getPosition() const;

            //=====================================================================
            // STATE QUERIES
            //=====================================================================

            glm::vec2 getTarget() const { return m_state.targetPos; }
            float getViewY() const { return m_state.viewY; }
            float getZoom() const { return m_state.zoom; }
            float getAngle() const { return m_state.angle; }
            float getPitch() const { return m_state.pitch; }

            int getScreenWidth() const { return m_state.width; }
            int getScreenHeight() const { return m_state.height; }
            float getAspect() const { return m_state.aspect; }

            /**
             * Update screen dimensions
             * Called on window resize
             */
            void setScreenSize(int width, int height);

            //=====================================================================
            // SMOOTHING CONTROL
            //=====================================================================

            void enableSmoothing(bool enable) { m_smoothingEnabled = enable; }
            bool isSmoothingEnabled() const { return m_smoothingEnabled; }
            void setSmoothingFactor(float factor) { m_smoothingFactor = factor; }

        private:
            //=====================================================================
            // INTERNAL MATRIX UPDATES
            //=====================================================================

            /**
             * Rebuild view matrix from current state
             * Called automatically when needed
             */
            void updateViewMatrix();

            /**
             * Rebuild projection matrix from current state
             * Called automatically when needed
             */
            void updateProjMatrix();

            /**
             * Rebuild frustum from view-projection matrix
             * Called after matrix updates
             */
            void updateFrustum();

            /**
             * Apply smooth interpolation to target position
             */
            void applySmoothingToTarget(float deltaTime);

            /**
             * Apply smooth interpolation to zoom
             */
            void applySmoothingToZoom(float deltaTime);

            /**
             * Update velocity tracking
             * Called by: update()
             */
            void updateVelocity(float deltaTime);
        };

    } // namespace Core

} // namespace VoxelEngine