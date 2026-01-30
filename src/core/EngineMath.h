#pragma once
#include <glm/glm.hpp>
#include <glm/ext/matrix_transform.hpp>
#include <glm/ext/matrix_clip_space.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <cmath>
#include <array>
#include <vector>

/**
 * EngineMath.h
 * 
 * Core mathematical primitives for the voxel engine.
 * Provides spatial types (AABB, Frustum, Plane) used throughout the system.
 * 
 * IMPORTANT: This system does NOT use chunks. All spatial subdivision is handled
 * by the octree CacheNode system with 1M voxel limits per node.
 */

namespace VoxelEngine
{

	namespace Core
	{

		//=============================================================================
		// SPATIAL TYPES
		//=============================================================================

		/**
		 * Pure voxel data: position + color
		 * 16 bytes per voxel (12 + 4)
		 * 
		 * At 1M voxels per node: ~16 MB per leaf cache
		 */
		struct Voxel
		{
			glm::vec3 position;  // World position (12 bytes)
			uint32_t color;      // ARGB color (4 bytes)

			Voxel() : position(0.0f), color(0xFFFFFFFF) {}
			Voxel(const glm::vec3& pos, uint32_t col) : position(pos), color(col) {}

			/**
			 * Sorting for cache locality during face extraction
			 * Z-X-Y ordering optimizes linear memory access
			 */
			bool operator<(const Voxel& other) const
			{
				if (position.z != other.position.z) return position.z < other.position.z;
				if (position.x != other.position.x) return position.x < other.position.x;
				return position.y < other.position.y;
			}
		};

		//=============================================================================
		// AXIS-ALIGNED BOUNDING BOX
		//=============================================================================

		/**
		 * Axis-Aligned Bounding Box
		 * 
		 * Used by:
		 * - CacheNode to define spatial bounds of octree nodes
		 * - Frustum culling to test visibility
		 * - Camera screen projection calculations
		 * - Face extraction to query voxel regions
		 */
		struct AABB
		{
			glm::vec3 min, max;

			AABB() = default;
			AABB(const glm::vec3& min, const glm::vec3& max) : min(min), max(max) {}

			/**
			 * Test if a point lies within this AABB
			 * Used during voxel queries and spatial lookups
			 */
			bool contains(const glm::vec3& point) const
			{
				return point.x >= min.x && point.x <= max.x &&
					point.y >= min.y && point.y <= max.y &&
					point.z >= min.z && point.z <= max.z;
			}

			/**
			 * Test if this AABB intersects another AABB
			 * Used during octree traversal and collision detection
			 */
			bool intersects(const AABB& other) const
			{
				return min.x <= other.max.x && max.x >= other.min.x &&
					min.y <= other.max.y && max.y >= other.min.y &&
					min.z <= other.max.z && max.z >= other.min.z;
			}

			/**
			 * Get the 8 corner points of this AABB
			 * Used for screen projection calculations and frustum testing
			 */
			std::vector<glm::vec3> getCorners() const
			{
				return {
					glm::vec3(min.x, min.y, min.z),
					glm::vec3(max.x, min.y, min.z),
					glm::vec3(max.x, max.y, min.z),
					glm::vec3(min.x, max.y, min.z),
					glm::vec3(min.x, min.y, max.z),
					glm::vec3(max.x, min.y, max.z),
					glm::vec3(max.x, max.y, max.z),
					glm::vec3(min.x, max.y, max.z)
				};
			}

			/**
			 * Get center point of AABB
			 */
			glm::vec3 getCenter() const
			{
				return (min + max) * 0.5f;
			}

			/**
			 * Get size (extent) of AABB
			 */
			glm::vec3 getSize() const
			{
				return max - min;
			}

			/**
			 * Get the longest edge dimension
			 * CRITICAL: Used for screen-space split decision
			 * "Split if longest edge projected on screen > region resolution"
			 */
			float getLongestEdge() const
			{
				glm::vec3 size = getSize();
				return glm::max(size.x, glm::max(size.y, size.z));
			}
		};

		//=============================================================================
		// PLANE
		//=============================================================================

		/**
		 * 3D Plane represented as ax + by + cz + d = 0
		 * Used exclusively for frustum culling calculations
		 */
		struct Plane
		{
			glm::vec3 normal;  // (a, b, c)
			float distance;    // d

			Plane() : normal(0.0f, 1.0f, 0.0f), distance(0.0f) {}
			Plane(const glm::vec3& n, float d) : normal(glm::normalize(n)), distance(d) {}
			Plane(const glm::vec3& point, const glm::vec3& n)
				: normal(glm::normalize(n))
				, distance(-glm::dot(normal, point)) {}

			/**
			 * Calculate signed distance from plane to point
			 * Positive = in front, Negative = behind
			 */
			float distanceToPoint(const glm::vec3& point) const { return glm::dot(point, normal) + distance; }

			/**
			 * Normalize the plane equation
			 */
			void normalize()
			{
				float mag = glm::length(normal);
				normal /= mag;
				distance /= mag;
			}

			/**
			 * Find intersection point of 3 planes
			 * Used for frustum corner calculation
			 */
			static glm::vec3 intersectPlanes(const Plane& p1, const Plane& p2, const Plane& p3)
			{
				glm::mat3 m(p1.normal, p2.normal, p3.normal);
				glm::vec3 d(-p1.distance, -p2.distance, -p3.distance);
				return glm::inverse(m) * d;
			}
		};

		//=============================================================================
		// FRUSTUM
		//=============================================================================

		/**
		 * View Frustum for culling
		 *
		 * Pipeline Integration:
		 * 1. Camera generates frustum from view-projection matrix
		 * 2. FastVoxelStorage uses frustum to cull octree nodes during face extraction
		 * 3. Renderer uses frustum for additional mesh culling
		 *
		 * Planes ordered as: [0]=left, [1]=right, [2]=bottom, [3]=top, [4]=near, [5]=far
		 */
		struct Frustum
		{
			std::array<Plane, 6> planes;

			enum FrustumIntersection
			{
				OUTSIDE = 0,   // Completely outside frustum (cull)
				INTERSECT = 1, // Partially inside (descend octree)
				INSIDE = 2     // Completely inside (extract all)
			};

			/**
			 * Extract frustum planes from view-projection matrix
			 * Called by Camera after matrix updates
			 */
			void setFromMatrix(const glm::mat4& viewProj)
			{
				// Left plane
				planes[0] = Plane(
					glm::vec3(viewProj[0][3] + viewProj[0][0],
							  viewProj[1][3] + viewProj[1][0],
							  viewProj[2][3] + viewProj[2][0]),
					viewProj[3][3] + viewProj[3][0]
				);

				// Right plane
				planes[1] = Plane(
					glm::vec3(viewProj[0][3] - viewProj[0][0],
							  viewProj[1][3] - viewProj[1][0],
							  viewProj[2][3] - viewProj[2][0]),
					viewProj[3][3] - viewProj[3][0]
				);

				// Bottom plane
				planes[2] = Plane(
					glm::vec3(viewProj[0][3] + viewProj[0][1],
							  viewProj[1][3] + viewProj[1][1],
							  viewProj[2][3] + viewProj[2][1]),
					viewProj[3][3] + viewProj[3][1]
				);

				// Top plane
				planes[3] = Plane(
					glm::vec3(viewProj[0][3] - viewProj[0][1],
							  viewProj[1][3] - viewProj[1][1],
							  viewProj[2][3] - viewProj[2][1]),
					viewProj[3][3] - viewProj[3][1]
				);

				// Near plane
				planes[4] = Plane(
					glm::vec3(viewProj[0][3] + viewProj[0][2],
							  viewProj[1][3] + viewProj[1][2],
							  viewProj[2][3] + viewProj[2][2]),
					viewProj[3][3] + viewProj[3][2]
				);

				// Far plane
				planes[5] = Plane(
					glm::vec3(viewProj[0][3] - viewProj[0][2],
							  viewProj[1][3] - viewProj[1][2],
							  viewProj[2][3] - viewProj[2][2]),
					viewProj[3][3] - viewProj[3][2]
				);

				// Normalize all planes
				for (auto& plane : planes)
				{
					plane.normalize();
				}
			}

			/**
			 * Test if point is inside frustum
			 * Used for quick point rejection
			 */
			bool containsPoint(const glm::vec3& point) const
			{
				for (const auto& plane : planes)
				{
					if (plane.distanceToPoint(point) < 0)
						return false;
				}
				return true;
			}

			/**
			 * Test if AABB intersects or is inside frustum
			 *
			 * CRITICAL: Used during octree traversal
			 * - OUTSIDE: Skip this node and all children
			 * - INSIDE: Extract all faces without further checks
			 * - INTERSECT: Continue descending octree, test children
			 */
			FrustumIntersection containsAABB(const AABB& box) const
			{
				FrustumIntersection result = INSIDE;
				glm::vec3 center = box.getCenter();
				glm::vec3 halfExtent = (box.max - box.min) * 0.5f;

				for (const auto& plane : planes)
				{
					// Project AABB onto plane normal
					float projectedRadius =
						glm::abs(halfExtent.x * plane.normal.x) +
						glm::abs(halfExtent.y * plane.normal.y) +
						glm::abs(halfExtent.z * plane.normal.z);

					float centerDistance = plane.distanceToPoint(center);

					// Completely outside this plane
					if (centerDistance < -projectedRadius)
					{
						return OUTSIDE;
					}

					// Partially outside this plane
					if (centerDistance < projectedRadius)
					{
						result = INTERSECT;
					}
				}

				return result;
			}

			/**
			 * Test if sphere intersects frustum
			 * Alternative culling method for specific use cases
			 */
			FrustumIntersection containsSphere(const glm::vec3& center, float radius) const
			{
				FrustumIntersection result = INSIDE;

				for (const auto& plane : planes)
				{
					float distance = plane.distanceToPoint(center);

					if (distance < -radius)
					{
						return OUTSIDE;
					}
					else if (distance < radius)
					{
						result = INTERSECT;
					}
				}

				return result;
			}

			/**
			 * Get the 8 corner points of the frustum
			 * Used for debugging visualization
			 */
			void getCorners(glm::vec3* corners) const
			{
				// Near plane corners
				corners[0] = Plane::intersectPlanes(planes[4], planes[0], planes[2]);  // near-left-bottom
				corners[1] = Plane::intersectPlanes(planes[4], planes[1], planes[2]);  // near-right-bottom
				corners[2] = Plane::intersectPlanes(planes[4], planes[1], planes[3]);  // near-right-top
				corners[3] = Plane::intersectPlanes(planes[4], planes[0], planes[3]);  // near-left-top

				// Far plane corners
				corners[4] = Plane::intersectPlanes(planes[5], planes[0], planes[2]);  // far-left-bottom
				corners[5] = Plane::intersectPlanes(planes[5], planes[1], planes[2]);  // far-right-bottom
				corners[6] = Plane::intersectPlanes(planes[5], planes[1], planes[3]);  // far-right-top
				corners[7] = Plane::intersectPlanes(planes[5], planes[0], planes[3]);  // far-left-top
			}
		};

		//=============================================================================
		// RAY
		//=============================================================================

		/**
		 * Ray for raycasting operations
		 * Used for mouse picking and voxel editing (if enabled)
		 */
		struct Ray
		{
			glm::vec3 origin;
			glm::vec3 direction; // Must be normalized

			Ray() : origin(0.0f), direction(0.0f, 0.0f, 1.0f) {}
			Ray(const glm::vec3& o, const glm::vec3& d)
				: origin(o), direction(glm::normalize(d)) {}

			/**
			 * Get point along ray at distance t
			 */
			glm::vec3 at(float t) const
			{
				return origin + direction * t;
			}

			/**
			 * Test ray-AABB intersection
			 * Returns true if hit, sets tMin to entry distance
			 */
			bool intersectsAABB(const AABB& box, float& tMin, float& tMax) const
			{
				glm::vec3 invDir = 1.0f / direction;
				glm::vec3 t0 = (box.min - origin) * invDir;
				glm::vec3 t1 = (box.max - origin) * invDir;

				glm::vec3 tMin3 = glm::min(t0, t1);
				glm::vec3 tMax3 = glm::max(t0, t1);

				tMin = glm::max(glm::max(tMin3.x, tMin3.y), tMin3.z);
				tMax = glm::min(glm::min(tMax3.x, tMax3.y), tMax3.z);

				return tMax >= tMin && tMax >= 0.0f;
			}
		};

	} // namespace Core

} // namespace VoxelEngine