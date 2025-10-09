#pragma once
#include <glm/glm.hpp>
#include <glm/ext/matrix_transform.hpp>
#include <glm/ext/matrix_clip_space.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <cmath>
#include <array>
#include <vector>

namespace VoxelEngine
{

	namespace Core
	{

		// Spatial Types

		// Constants for chunk operations
		constexpr int32_t CHUNK_SIZE_SHIFT = 5;  // log2(32)
		constexpr int32_t CHUNK_SIZE = 1 << CHUNK_SIZE_SHIFT;  // 32
		constexpr int32_t CHUNK_MASK = CHUNK_SIZE - 1;  // 31

		// Global voxel position in world
		struct VoxelPos
		{
			glm::ivec3 pos;

			VoxelPos() = default;
			VoxelPos(int32_t x, int32_t y, int32_t z) : pos(x, y, z) {}
			VoxelPos(glm::ivec3 pos) : pos(pos) {}
			VoxelPos(int32_t v) : pos(v) {}

			VoxelPos(const VoxelPos& other) = default;
			VoxelPos& operator=(const VoxelPos& other)
			{
				if (this != &other)
				{
					pos = other.pos;
				}
				return *this;
			}
			VoxelPos(VoxelPos&& other) noexcept = default;
			VoxelPos& operator=(VoxelPos&& other) noexcept = default;

			// Convert to chunk coordinate
			struct ChunkPos toChunk() const;

			// Convert to local position within chunk
			struct LocalPos toLocal() const;

			// Manhattan distance (useful for diamond-shaped isometric loading)
			int32_t manhattanDistance(const VoxelPos& other) const
			{
				return std::abs(pos.x - other.pos.x) +
					   std::abs(pos.y - other.pos.y) +
					   std::abs(pos.z - other.pos.z);
			}

			VoxelPos operator+(const VoxelPos& other) const { return VoxelPos(this->pos + other.pos); }
			VoxelPos operator-(const VoxelPos& other) const { return VoxelPos(this->pos - other.pos); }
			bool operator==(const VoxelPos& other) const { return this->pos == other.pos; }
		};

		// Chunk coordinate in world
		struct ChunkPos
		{
			glm::ivec3 pos;

			ChunkPos() = default;
			ChunkPos(int32_t x, int32_t y, int32_t z) : pos(x, y, z) {}
			ChunkPos(glm::ivec3 pos) : pos(pos) {}
			ChunkPos(int32_t v) : pos(v) {}

			ChunkPos(const ChunkPos& other) = default;
			ChunkPos& operator=(const ChunkPos& other)
			{
				if (this != &other)
				{
					pos = other.pos;
				}
				return *this;
			}
			ChunkPos(ChunkPos&& other) noexcept = default;
			ChunkPos& operator=(ChunkPos&& other) noexcept = default;

			// Convert to world pos of chunk origin
			VoxelPos toWorld() const
			{
				return { pos.x << CHUNK_SIZE_SHIFT,
						 pos.y << CHUNK_SIZE_SHIFT,
						 pos.z << CHUNK_SIZE_SHIFT };
			}

			// Manhattan distance for isometric diamond loading pattern
			int32_t manhattanDistance(const ChunkPos& other) const
			{
				return std::abs(pos.x - other.pos.x) +
					   std::abs(pos.y - other.pos.y) +
					   std::abs(pos.z - other.pos.z);
			}

			bool operator==(const ChunkPos& other) const { return this->pos == other.pos; }
		};

		// Local position within a chunk
		struct LocalPos
		{
			glm::ivec3 pos;

			LocalPos() = default;
			LocalPos(uint8_t x, uint8_t y, uint8_t z) : pos(x, y, z) {}
			LocalPos(glm::ivec3 pos) : pos(pos) {}
			LocalPos(uint8_t v) : pos(v) {}

			LocalPos(const LocalPos& other) = default;
			LocalPos& operator=(const LocalPos& other)
			{
				if (this != &other)
				{
					pos = other.pos;
				}
				return *this;
			}
			LocalPos(LocalPos&& other) noexcept = default;
			LocalPos& operator=(LocalPos&& other) noexcept = default;

			// Convert to array index for flat storage
			size_t toIndex() const
			{
				return pos.x + (pos.z * CHUNK_SIZE) + (pos.y * CHUNK_SIZE * CHUNK_SIZE);
			}

			// Create from flat array index
			static LocalPos fromIndex(size_t index)
			{
				return {
					static_cast<uint8_t>(index % CHUNK_SIZE),
					static_cast<uint8_t>((index / (CHUNK_SIZE * CHUNK_SIZE)) % CHUNK_SIZE),
					static_cast<uint8_t>((index / CHUNK_SIZE) % CHUNK_SIZE)
				};
			}

			// Check if on chunk boundary
			bool isOnBoundary() const
			{
				return pos.x == 0 || pos.x == CHUNK_SIZE - 1 ||
					pos.y == 0 || pos.y == CHUNK_SIZE - 1 ||
					pos.z == 0 || pos.z == CHUNK_SIZE - 1;
			}
		};

		// Inline implementations
		inline ChunkPos VoxelPos::toChunk() const
		{
			return {
				pos.x >> CHUNK_SIZE_SHIFT,
				pos.y >> CHUNK_SIZE_SHIFT,
				pos.z >> CHUNK_SIZE_SHIFT
			};
		}

		inline LocalPos VoxelPos::toLocal() const
		{
			return {
				static_cast<uint8_t>(pos.x & CHUNK_MASK),
				static_cast<uint8_t>(pos.y & CHUNK_MASK),
				static_cast<uint8_t>(pos.z & CHUNK_MASK)
			};
		}

		// Utility Types

		struct AABB
		{
			glm::vec3 min, max;

			AABB() = default;
			AABB(const glm::vec3& min, const glm::vec3& max) : min(min), max(max) {}

			bool contains(const glm::vec3& point) const
			{
				return point.x >= min.x && point.x <= max.x &&
					point.y >= min.y && point.y <= max.y &&
					point.z >= min.z && point.z <= max.z;
			}

			bool intersects(const AABB& other) const
			{
				return min.x <= other.max.x && max.x >= other.min.x &&
					min.y <= other.max.y && max.y >= other.min.y &&
					min.z <= other.max.z && max.z >= other.min.z;
			}

			std::vector<glm::vec3> getCorners() const
			{
				std::vector<glm::vec3> corners;

				// The corners are combinations of the min and max coordinates for each axis.
				// For a 3D box, there are 8 corners (2 * 2 * 2).
				corners.push_back(glm::vec3(min.x, min.y, min.z)); // 0: min x, min y, min z
				corners.push_back(glm::vec3(max.x, min.y, min.z)); // 1: max x, min y, min z
				corners.push_back(glm::vec3(max.x, max.y, min.z)); // 2: max x, max y, min z
				corners.push_back(glm::vec3(min.x, max.y, min.z)); // 3: min x, max y, min z
				corners.push_back(glm::vec3(min.x, min.y, max.z)); // 4: min x, min y, max z
				corners.push_back(glm::vec3(max.x, min.y, max.z)); // 5: max x, min y, max z
				corners.push_back(glm::vec3(max.x, max.y, max.z)); // 6: max x, max y, max z
				corners.push_back(glm::vec3(min.x, max.y, max.z)); // 7: min x, max y, max z

				return corners;
			}
		};

		struct Ray
		{
			glm::vec3 origin;
			glm::vec3 direction;

			Ray() = default;
			Ray(const glm::vec3& origin, const glm::vec3& direction) : origin(origin), direction(direction) {}

			glm::vec3 pointAt(float t) const { return origin + direction * t; }
		};

		struct Plane
		{
			glm::vec3 normal;
			float distance;

			Plane() = default;
			Plane(const glm::vec3& normal, float distance) : normal(normal), distance(distance) {}

			float distanceToPoint(const glm::vec3& point) const { return glm::dot(point, normal) + distance; }

			static glm::vec3 intersectPlanes(const Plane& p1, const Plane& p2, const Plane& p3)
			{
				// Plane equation: Ax + By + Cz + D = 0
				// Compute determinant
				glm::mat3 m(p1.normal, p2.normal, p3.normal);
				float det = glm::determinant(m);

				if (fabs(det) < 1e-6f)
				{
					// Planes don't intersect at a single point
					return glm::vec3(0.0f);
				}

				// Solve for intersection point
				glm::vec3 point = (
					glm::cross(p2.normal, p3.normal) * (-p1.distance) +
					glm::cross(p3.normal, p1.normal) * (-p2.distance) +
					glm::cross(p1.normal, p2.normal) * (-p3.distance)
					) / det;

				return point;
			}
		};

		struct Frustum
		{
			Plane planes[6]; // left, right, bottom, top, near, far

			enum FrustumIntersection
			{
				OUTSIDE,
				INTERSECT,
				INSIDE
			};

			void setFromMatrix(const glm::mat4& viewProj)
			{
				// Set frustum planes from view-projection matrix
				// Planes are in the form: Ax + By + Cz + D = 0

				// Left plane
				planes[0].normal.x = viewProj[0][3] + viewProj[0][0];
				planes[0].normal.y = viewProj[1][3] + viewProj[1][0];
				planes[0].normal.z = viewProj[2][3] + viewProj[2][0];
				planes[0].distance = viewProj[3][3] + viewProj[3][0];

				// Right plane
				planes[1].normal.x = viewProj[0][3] - viewProj[0][0];
				planes[1].normal.y = viewProj[1][3] - viewProj[1][0];
				planes[1].normal.z = viewProj[2][3] - viewProj[2][0];
				planes[1].distance = viewProj[3][3] - viewProj[3][0];

				// Bottom plane
				planes[2].normal.x = viewProj[0][3] + viewProj[0][1];
				planes[2].normal.y = viewProj[1][3] + viewProj[1][1];
				planes[2].normal.z = viewProj[2][3] + viewProj[2][1];
				planes[2].distance = viewProj[3][3] + viewProj[3][1];

				// Top plane
				planes[3].normal.x = viewProj[0][3] - viewProj[0][1];
				planes[3].normal.y = viewProj[1][3] - viewProj[1][1];
				planes[3].normal.z = viewProj[2][3] - viewProj[2][1];
				planes[3].distance = viewProj[3][3] - viewProj[3][1];

				// Near plane
				planes[4].normal.x = viewProj[0][3] + viewProj[0][2];
				planes[4].normal.y = viewProj[1][3] + viewProj[1][2];
				planes[4].normal.z = viewProj[2][3] + viewProj[2][2];
				planes[4].distance = viewProj[3][3] + viewProj[3][2];

				// Far plane
				planes[5].normal.x = viewProj[0][3] - viewProj[0][2];
				planes[5].normal.y = viewProj[1][3] - viewProj[1][2];
				planes[5].normal.z = viewProj[2][3] - viewProj[2][2];
				planes[5].distance = viewProj[3][3] - viewProj[3][2];

				// Normalize planes
				for (auto& plane : planes)
				{
					glm::length_t length = plane.normal.length();
					if (length > 0.0f)
					{
						plane.normal /= length;
						plane.distance /= length;
					}
				}
			}

			FrustumIntersection containsPoint(const glm::vec3& point) const
			{
				FrustumIntersection result = INSIDE;

				for (const auto& plane : planes)
				{
					float distance = plane.distanceToPoint(point);
					if (distance == 0)
					{
						result = INTERSECT;
					}
					else if (distance < 0)
					{
						result = OUTSIDE;
					}
				}
				return result;
			}

			FrustumIntersection containsAABB(const AABB& box) const
			{
				glm::vec3 center = (box.min + box.max) * 0.5f;
				glm::vec3 halfExtents = (box.max - box.min) * 0.5f;

				FrustumIntersection result;
				bool allPlanesInside = true;

				for (const auto& plane : planes)
				{
					// Calculate the projected half-extent onto the plane normal
					float halfExtentProjected =
						halfExtents.x * fabsf(plane.normal.x) +
						halfExtents.y * fabsf(plane.normal.y) +
						halfExtents.z * fabsf(plane.normal.z);

					// Calculate the signed distance from the AABB's center to the plane
					float centerDistance = glm::dot(plane.normal, center) + plane.distance;

					// Check for a complete cull
					if (centerDistance + halfExtentProjected < 0)
					{
						result = OUTSIDE;
						break;
					}

					// Check if not completely inside.
					// If even one plane does not fully contain the AABB, it must be intersecting.
					if (centerDistance - halfExtentProjected < 0)
					{
						allPlanesInside = false;
					}
				}

				if (allPlanesInside)
				{
					result = INSIDE;
				}
				else
				{
					result = INTERSECT;
				}

				return result;
			}

			FrustumIntersection containsSphere(const glm::vec3& point, float radius) const
			{
				FrustumIntersection result = INSIDE;

				for (const auto& plane : planes)
				{
					float distance = plane.distanceToPoint(point);

					if (distance < -radius)
					{
						result = OUTSIDE;
						break;
					}
					else if (distance < radius)
					{
						result = INTERSECT;
					}
				}
				return result;
			}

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

	} // namespace Core

} // namespace VoxelEngine

// Hash functions for use in unordered_map
namespace std
{
	template<>
	struct hash<VoxelEngine::Core::VoxelPos>
	{
		size_t operator()(const VoxelEngine::Core::VoxelPos& p) const
		{
			return ((size_t)p.pos.x * 73856093) ^ ((size_t)p.pos.y * 19349663) ^ ((size_t)p.pos.z * 83492791);
		}
	};

	template<>
	struct hash<VoxelEngine::Core::ChunkPos>
	{
		size_t operator()(const VoxelEngine::Core::ChunkPos& p) const
		{
			return ((size_t)p.pos.x * 73856093) ^ ((size_t)p.pos.y * 19349663) ^ ((size_t)p.pos.z * 83492791);
		}
	};
}