#include "Camera.h"
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <bx/math.h>
#include <iostream>
#include <cmath>

OrthoCamera::OrthoCamera()
    : m_angle(45.0f)
    , m_pitch(Constants::CAMERA_PITCH)
    , m_zoom(Constants::DEFAULT_ZOOM)
    , m_target(0.0, 0.0, 0.0) {
}

void OrthoCamera::rotate(int steps) {
    m_angle += static_cast<float>(steps) * Constants::CAMERA_ROTATION_STEP;
    m_angle = fmod(m_angle, 360.0f);
    if (m_angle < 0) m_angle += 360.0f;
    m_viewDirty = true;
    m_frustumDirty = true;
}

void OrthoCamera::zoom(float delta) {
    m_zoom *= delta;
    m_zoom = glm::clamp(m_zoom, 5.0f, 100.0f);
    m_projDirty = true;
    m_frustumDirty = true;
}

void OrthoCamera::pan(float dx, float dz) {
    // Pan relative to camera rotation
    float rad = glm::radians(m_angle);
    m_target.x += dx * cos(rad) - dz * sin(rad);
    m_target.z += dx * sin(rad) + dz * cos(rad);
    m_viewDirty = true;
    m_frustumDirty = true;
}

void OrthoCamera::setTarget(const glm::vec3& target) {
    m_target = target;
    m_viewDirty = true;
    m_frustumDirty = true;
}

glm::vec3 OrthoCamera::screenToWorld(float mouseX, float mouseY, float aspectRatio) {
    if (m_viewDirty) updateViewMatrix();
    if (m_projDirty) updateProjMatrix(aspectRatio);
    
    float ndcX = mouseX * 2.0f - 1.0f;
    float ndcY = -(mouseY * 2.0f - 1.0f);
    
    glm::vec4 ndcPos(ndcX, ndcY, 0.0f, 1.0f);
    glm::mat4 invViewProj = glm::inverse(m_projMatrix * m_viewMatrix);
    glm::vec4 worldPos = invViewProj * ndcPos;
    
    if (worldPos.w != 0.0f) {
        worldPos /= worldPos.w;
    }
    
    return glm::vec3(worldPos);
}

void OrthoCamera::updateViewMatrix() {
    m_viewMatrix = glm::lookAt(getPosition(), m_target, glm::vec3(0, 1, 0));
    m_viewDirty = false;
}

void OrthoCamera::updateProjMatrix(float aspectRatio) {
    float halfHeight = m_zoom;
    float halfWidth = halfHeight * aspectRatio;

    // Store for frustum culling
    m_orthoLeft = -halfWidth;
    m_orthoRight = halfWidth;
    m_orthoBottom = -halfWidth;
    m_orthoTop = halfHeight;

    bool homogeneousNdc = bgfx::getCaps()->homogeneousDepth;

    if (homogeneousNdc) {
        // For APIs with NDC z range [0, 1] like D3D
        m_projMatrix = glm::ortho(
            -halfWidth, halfWidth,
            -halfHeight, halfHeight,
            -1000.0f, 1000.0f
        );
    } else {
        // For APIs with NDC z range [-1, 1] like OpenGL
        m_projMatrix = glm::ortho(
            -halfWidth, halfWidth,
            -halfHeight, halfHeight,
            -1000.0f, 1000.0f
        );
    }

    m_projDirty = false;
}

void OrthoCamera::updateFrustumPlanes(float aspectRatio) {
    if (m_viewDirty) updateViewMatrix();
    if (m_projDirty) updateProjMatrix(aspectRatio);

    // For orthographic projection, frustum plane calculation is simple
    glm::mat4 viewProj = m_projMatrix * m_viewMatrix;
    extractFrustumPlanes(viewProj);

    m_frustumDirty = false;
}

void OrthoCamera::extractFrustumPlanes(const glm::mat4& viewProj) {
    // Extract frustum planes from view-projection matrix
    // Planes are in the form: Ax + By + Cz + D = 0

    // Left plane
    m_frustumPlanes[0].normal.x = viewProj[0][3] + viewProj[0][0];
    m_frustumPlanes[0].normal.y = viewProj[1][3] + viewProj[1][0];
    m_frustumPlanes[0].normal.z = viewProj[2][3] + viewProj[2][0];
    m_frustumPlanes[0].distance = viewProj[3][3] + viewProj[3][0];

    // Right plane
    m_frustumPlanes[1].normal.x = viewProj[0][3] - viewProj[0][0];
    m_frustumPlanes[1].normal.y = viewProj[1][3] - viewProj[1][0];
    m_frustumPlanes[1].normal.z = viewProj[2][3] - viewProj[2][0];
    m_frustumPlanes[1].distance = viewProj[3][3] - viewProj[3][0];

    // Bottom plane
    m_frustumPlanes[2].normal.x = viewProj[0][3] + viewProj[0][1];
    m_frustumPlanes[2].normal.y = viewProj[1][3] + viewProj[1][1];
    m_frustumPlanes[2].normal.z = viewProj[2][3] + viewProj[2][1];
    m_frustumPlanes[2].distance = viewProj[3][3] + viewProj[3][1];

    // Top plane
    m_frustumPlanes[3].normal.x = viewProj[0][3] - viewProj[0][1];
    m_frustumPlanes[3].normal.y = viewProj[1][3] - viewProj[1][1];
    m_frustumPlanes[3].normal.z = viewProj[2][3] - viewProj[2][1];
    m_frustumPlanes[3].distance = viewProj[3][3] - viewProj[3][1];

    // Near plane
    m_frustumPlanes[4].normal.x = viewProj[0][3] + viewProj[0][2];
    m_frustumPlanes[4].normal.y = viewProj[1][3] + viewProj[1][2];
    m_frustumPlanes[4].normal.z = viewProj[2][3] + viewProj[2][2];
    m_frustumPlanes[4].distance = viewProj[3][3] + viewProj[3][2];

    // Far plane
    m_frustumPlanes[5].normal.x = viewProj[0][3] - viewProj[0][2];
    m_frustumPlanes[5].normal.y = viewProj[1][3] - viewProj[1][2];
    m_frustumPlanes[5].normal.z = viewProj[2][3] - viewProj[2][2];
    m_frustumPlanes[5].distance = viewProj[3][3] - viewProj[3][2];

    // Normalize planes
    for (auto& plane : m_frustumPlanes) {
        float length = glm::length(plane.normal);
        if (length > 0.0f) {
            plane.normal /= length;
            plane.distance /= length;
        }
    }
}

bool OrthoCamera::isPointInFrustum(const glm::vec3& point) const {
    for (const auto& plane : m_frustumPlanes) {
        if (plane.distanceToPoint(point) < 0) {
            return false;
        }
    }
    return true;
}

bool OrthoCamera::isBoxInFrustum(const glm::vec3& min, const glm::vec3& max) const {
    // Test AABB against frustum planes
    for (const auto& plane : m_frustumPlanes) {
        // Find the positive vertex (furthest along the normal direction)
        glm::vec3 positiveVertex = min;
        if (plane.normal.x >= 0) positiveVertex.x = max.x;
        if (plane.normal.y >= 0) positiveVertex.y = max.y;
        if (plane.normal.z >= 0) positiveVertex.z = max.z;

        // If the positive vertex is behind the plane, the box is outside
        if (plane.distanceToPoint(positiveVertex) < 0) {
            return false;
        }
    }
    return true;
}

bool OrthoCamera::isSphereInFrustum(const glm::vec3& center, float radius) const {
    for (const auto& plane : m_frustumPlanes) {
        if (plane.distanceToPoint(center) < -radius) {
            return false;
        }
    }
    return true;
}

bool OrthoCamera::isBoxInOrthoView(const glm::vec3& min, const glm::vec3& max, float aspectRatio) const {
    // Simplified 2D culling for orthographic camera
    // Transform box corners to view space
    if (m_viewDirty) const_cast<OrthoCamera*>(this)->updateViewMatrix();
    if (m_projDirty) const_cast<OrthoCamera*>(this)->updateProjMatrix(aspectRatio);

    // Get the 8 corners of the box
    glm::vec3 corners[8] = {
        glm::vec3(min.x, min.y, min.z),
        glm::vec3(max.x, min.y, min.z),
        glm::vec3(min.x, max.y, min.z),
        glm::vec3(max.x, max.y, min.z),
        glm::vec3(min.x, min.y, max.z),
        glm::vec3(max.x, min.y, max.z),
        glm::vec3(min.x, max.y, max.z),
        glm::vec3(max.x, max.y, max.z)
    };

    // Transform to view space and check bounds
    float minX = FLT_MAX, maxX = -FLT_MAX;
    float minY = FLT_MAX, maxY = -FLT_MAX;

    for (const auto& corner : corners) {
        glm::vec4 viewPos = m_viewMatrix * glm::vec4(corner, 1.0f);
        minX = std::min(minX, viewPos.x);
        maxX = std::max(maxX, viewPos.x);
        minY = std::min(minY, viewPos.y);
        maxY = std::max(maxY, viewPos.y);
    }

    // Check against orthographic bounds
    return !(maxX < m_orthoLeft || minX > m_orthoRight ||
             maxY < m_orthoBottom || minY > m_orthoTop);
}

void OrthoCamera::getViewMatrix(float* outMatrix) {
    if (m_viewDirty) updateViewMatrix();
    memcpy(outMatrix, glm::value_ptr(m_viewMatrix), sizeof(float) * 16);
}

void OrthoCamera::getProjMatrix(float* outMatrix, float aspectRatio) {
    if (m_projDirty) updateProjMatrix(aspectRatio);
    if (m_frustumDirty) updateFrustumPlanes(aspectRatio);
    memcpy(outMatrix, glm::value_ptr(m_projMatrix), sizeof(float) * 16);
}

glm::vec3 OrthoCamera::getPosition() const {
    float rad = glm::radians(m_angle);
    float pitchRad = glm::radians(m_pitch);
    float distance = 250.0f;

    glm::vec3 pos;
    pos.x = m_target.x + distance * cos(rad) * cos(pitchRad);
    pos.y = m_target.y + distance * sin(pitchRad);
    pos.z = m_target.z + distance * sin(rad) * cos(pitchRad);

    return pos;
}