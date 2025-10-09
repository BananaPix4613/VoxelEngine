#pragma once
#include "EngineMath.h"
#include <bgfx/bgfx.h>
#include <bx/math.h>
#include <vector>
#include <array>

namespace VoxelEngine
{

    namespace Core
    {

        class OrthoCamera
        {
        public:
            // View configuration
            struct Config
            {
                // Chunk render distance
                int renderDistance = 6;

                // Cached frustum dimensions for orthographic projection
                float orthoLeft, orthoRight;
                float orthoBottom, orthoTop;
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

            // View state
            struct ViewState
            {
                float angle;          // Horizontal rotation (0-360)
                float pitch;          // Vertical angle (locked)
                float viewY;          // Height of viewpoint
                float zoom;           // Orthographic scale
                glm::vec2 targetPos;  // Look-at target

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

            // Smooth movement
            glm::vec2 m_targetSmooth;
            float m_targetZoom;
            float m_targetY;
            bool m_smoothingEnabled = false;
            float m_smoothingFactor = 0.15f;

        public:
            OrthoCamera(const Config& cfg = Config());

            // Set view center in world coordinates
            void setTarget(const glm::vec2& targetPos);
            void setViewY(float y);

            // Zoom control
            void setZoom(float zoom);
            void zoom(float delta);

            // Pan control
            void pan(float dx, float dz);
            void panScreen(float dx, float dy);

            // Rotation
            void rotate(int steps);

            // Update view
            void update(float deltaTime);
            
            // Matrix getters
            glm::mat4 getViewMatrix();
            glm::mat4 getProjMatrix();

            // Chunk handlers
            void getVisibleChunkRange(ChunkPos& minChunk, ChunkPos& maxChunk) const;
            std::vector<ChunkPos> getVisibleChunks() const;

            // Getters
            const ViewState& getState() const { return m_state; }
            glm::vec3 getPosition() const;
            glm::vec2 getTarget() const { return m_state.targetPos; }
            float getViewY() const { return m_state.viewY; }
            float getZoom() const { return m_state.zoom; }
            float getAngle() const { return m_state.angle; }
            const Config& getConfig() const { return m_config; }

            // Setters
            void setScreenSize(int width, int height);
            void setSmoothingEnabled(bool enabled) { m_smoothingEnabled = enabled; }
            void setSmoothingFactor(float factor) { m_smoothingFactor = factor; }
            void setConfig(const Config& cfg) { m_config = cfg; }

            // Frustum culling
            bool isPointInFrustum(const glm::vec3& point) const;
            bool isBoxInFrustum(const AABB& box) const;
            bool isSphereInFrustum(const glm::vec3& center, float radius) const;

            // Utility
            glm::vec3 screenToWorld(float mouseX, float mouseY);

        private:
            void updateViewMatrix();
            void updateProjMatrix();
            void updateFrustum();

            // Calculate diamond distance for isometric culling
            float diamondDistance(const ChunkPos& chunk) const;

            // Smooth interpolation helpers
            void applySmoothingToTarget(float deltaTime);
            void applySmoothingToZoom(float deltaTime);
        };

    } // namespace Core

} // namespace VoxelEngine