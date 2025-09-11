#pragma once
#include "../utils/Types.h"
#include <bgfx/bgfx.h>
#include <bx/math.h>
#include <array>

// Frustum plane for culling
struct FrustumPlane {
    glm::vec3 normal;
    float distance;

    FrustumPlane() : normal(0, 1, 0), distance(0) {}
    FrustumPlane(const glm::vec3& n, float d) : normal(n), distance(d) {}

    // Distance from point to plane
    float distanceToPoint(const glm::vec3& point) const {
        return glm::dot(normal, point) + distance;
    }
};

class OrthoCamera {
private:
    float m_angle;          // Horizontal rotation (0-360)
    float m_pitch;          // Vertical angle (locked)
    float m_zoom;           // Orthographic scale
    glm::vec3 m_target;      // Look-at target

    // Cached matrices
    glm::mat4 m_viewMatrix;
    glm::mat4 m_projMatrix;
    bool m_viewDirty = true;
    bool m_projDirty = true;

    // Frustum planes for culling (6 planes: left, right, bottom, top, near, far)
    std::array<FrustumPlane, 6> m_frustumPlanes;
    bool m_frustumDirty = true;

    // Cached frustum dimensions for orthographic projection
    float m_orthoLeft, m_orthoRight;
    float m_orthoBottom, m_orthoTop;
    float m_nearPlane = -1000.0f;
    float m_farPlane = 1000.0f;

public:
    OrthoCamera();

    // Camera control
    void rotate(int steps);
    void zoom(float delta);
    void pan(float dx, float dz);
    void setTarget(const glm::vec3& target);

    // Matrix getters (bgfx needs float arrays)
    void getViewMatrix(float* outMatrix);
    void getProjMatrix(float* outMatrix, float aspectRatio);

    // Getters
    glm::vec3 getPosition() const;
    glm::vec3 getTarget() const { return m_target; };
    float getZoom() const { return m_zoom; }
    float getAngle() const { return m_angle; }

    // Frustum culling
    bool isPointInFrustum(const glm::vec3& point) const;
    bool isBoxInFrustum(const glm::vec3& min, const glm::vec3& max) const;
    bool isSphereInFrustum(const glm::vec3& center, float radius) const;

    // For orthographic cameras, we can also do simple 2D culling
    bool isBoxInOrthoView(const glm::vec3& min, const glm::vec3& max, float aspectRatio) const;

    // Utility
    glm::vec3 screenToWorld(float mouseX, float mouseY, float aspectRatio);

private:
    void updateViewMatrix();
    void updateProjMatrix(float aspectRatio);
    void updateFrustumPlanes(float aspectRatio);

    // Extract frustum planes from view-projection matrix
    void extractFrustumPlanes(const glm::mat4& viewProj);
};