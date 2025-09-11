#pragma once
#include <cstdint>
#include <functional>
#include <cmath>

namespace VoxelEngine
{

	namespace Core
	{

		// ============================================================================
		// Basic Math Types
		// ============================================================================

		struct Vec2
		{
			float x, y;

			Vec2() = default;
			Vec2(float x, float y) : x(x), y(y)
			{
			}

			Vec2 operator+(const Vec2& other) const
			{
				return { x + other.x, y + other.y };
			}
			Vec2 operator-(const Vec2& other) const
			{
				return { x - other.x, y - other.y };
			}
			Vec2 operator*(float s) const
			{
				return { x * s, y * s };
			}

			float length() const
			{
				return std::sqrt(x * x + y * y);
			}
			float lengthSquared() const
			{
				return x * x + y * y;
			}
		};

		struct Vec3
		{
			float x, y, z;

			Vec3() = default;
			Vec3(float x, float y, float z) : x(x), y(y), z(z)
			{
			}

			Vec3 operator+(const Vec3& other) const
			{
				return { x + other.x, y + other.y, z + other.z };
			}
			Vec3 operator-(const Vec3& other) const
			{
				return { x - other.x, y - other.y, z - other.z };
			}
			Vec3 operator*(float s) const
			{
				return { x * s, y * s, z * s };
			}

			float length() const
			{
				return std::sqrt(x * x + y * y + z * z);
			}
			float lengthSquared() const
			{
				return x * x + y * y + z * z;
			}

			Vec3 cross(const Vec3& other) const
			{
				return {
					y * other.z - z * other.y,
					z * other.x - x * other.z,
					x * other.y - y * other.x
				};
			}

			float dot(const Vec3& other) const
			{
				return x * other.x + y * other.y + z * other.z;
			}
		};

		struct Vec4
		{
			float x, y, z, w;

			Vec4() = default;
			Vec4(float x, float y, float z, float w) : x(x), y(y), z(z), w(w)
			{
			}
			Vec4(const Vec3& v, float w) : x(v.x), y(v.y), z(v.z), w(w)
			{
			}
		};

		struct Mat4
		{
			float m[16]; // Column-major order

			Mat4() = default;

			static Mat4 identity();
			static Mat4 orthographic(float left, float right, float bottom, float top, float near, float far);
			static Mat4 lookAt(const Vec3& eye, const Vec3& center, const Vec3& up);
			static Mat4 translate(const Vec3& v);
			static Mat4 scale(const Vec3& v);

			Mat4 operator*(const Mat4& other) const;
			Vec4 operator*(const Vec4& v) const;

			Mat4 inverse() const;
			Mat4 transpose() const;
		};

		// ============================================================================
		// Spatial Types
		// ============================================================================

		// Constants for chunk operations
		constexpr int32_t CHUNK_SIZE_SHIFT = 5;  // log2(32)
		constexpr int32_t CHUNK_SIZE = 1 << CHUNK_SIZE_SHIFT;  // 32
		constexpr int32_t CHUNK_MASK = CHUNK_SIZE - 1;  // 31

		// Global voxel position in world
		struct VoxelPos
		{
			int32_t x, y, z;

			VoxelPos() = default;
			VoxelPos(int32_t x, int32_t y, int32_t z) : x(x), y(y), z(z)
			{
			}

			// Convert to chunk coordinate
			struct ChunkPos toChunk() const;

			// Convert to local position within chunk
			struct LocalPos toLocal() const;

			// Manhattan distance (useful for diamond-shaped isometric loading)
			int32_t manhattanDistance(const VoxelPos& other) const
			{
				return std::abs(x - other.x) + std::abs(y - other.y) + std::abs(z - other.z);
			}

			VoxelPos operator+(const VoxelPos& other) const
			{
				return { x + other.x, y + other.y, z + other.z };
			}

			VoxelPos operator-(const VoxelPos& other) const
			{
				return { x - other.x, y - other.y, z - other.z };
			}

			bool operator==(const VoxelPos& other) const
			{
				return x == other.x && y == other.y && z == other.z;
			}
		};

		// Chunk coordinate in world
		struct ChunkPos
		{
			int32_t x, y, z;

			ChunkPos() = default;
			ChunkPos(int32_t x, int32_t y, int32_t z) : x(x), y(y), z(z)
			{
			}

			// Convert to world position of chunk origin
			VoxelPos toWorld() const
			{
				return { x << CHUNK_SIZE_SHIFT, y << CHUNK_SIZE_SHIFT, z << CHUNK_SIZE_SHIFT };
			}

			// Distance for chunk loading
			int32_t distanceSquared(const ChunkPos& other) const
			{
				int32_t dx = x - other.x;
				int32_t dy = y - other.y;
				int32_t dz = z - other.z;
				return dx * dx + dy * dy + dz * dz;
			}

			// Manhattan distance for isometric diamond loading pattern
			int32_t manhattanDistance(const ChunkPos& other) const
			{
				return std::abs(x - other.x) + std::abs(y - other.y) + std::abs(z - other.z);
			}

			bool operator==(const ChunkPos& other) const
			{
				return x == other.x && y == other.y && z == other.z;
			}
		};

		// Local position within a chunk
		struct LocalPos
		{
			uint8_t x, y, z;

			LocalPos() = default;
			LocalPos(uint8_t x, uint8_t y, uint8_t z) : x(x), y(y), z(z)
			{
			}

			// Convert to array index for flat storage
			size_t toIndex() const
			{
				return x + (z * CHUNK_SIZE) + (y * CHUNK_SIZE * CHUNK_SIZE);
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
				return x == 0 || x == CHUNK_SIZE - 1 ||
					y == 0 || y == CHUNK_SIZE - 1 ||
					z == 0 || z == CHUNK_SIZE - 1;
			}
		};

		// Inline implementations
		inline ChunkPos VoxelPos::toChunk() const
		{
			return {
				x >> CHUNK_SIZE_SHIFT,
				y >> CHUNK_SIZE_SHIFT,
				z >> CHUNK_SIZE_SHIFT
			};
		}

		inline LocalPos VoxelPos::toLocal() const
		{
			return {
				static_cast<uint8_t>(x & CHUNK_MASK),
				static_cast<uint8_t>(y & CHUNK_MASK),
				static_cast<uint8_t>(z & CHUNK_MASK)
			};
		}

		// ============================================================================
		// Utility Types
		// ============================================================================

		struct AABB
		{
			Vec3 min, max;

			AABB() = default;
			AABB(const Vec3& min, const Vec3& max) : min(min), max(max)
			{
			}

			bool contains(const Vec3& point) const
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
		};

		struct Ray
		{
			Vec3 origin;
			Vec3 direction;

			Ray() = default;
			Ray(const Vec3& origin, const Vec3& direction) : origin(origin), direction(direction)
			{
			}

			Vec3 pointAt(float t) const
			{
				return origin + direction * t;
			}
		};

		struct Plane
		{
			Vec3 normal;
			float distance;

			Plane() = default;
			Plane(const Vec3& normal, float distance) : normal(normal), distance(distance)
			{
			}

			float distanceToPoint(const Vec3& point) const
			{
				return normal.dot(point) + distance;
			}
		};

		struct Frustum
		{
			Plane planes[6]; // left, right, bottom, top, near, far

			bool containsPoint(const Vec3& point) const
			{
				for (const auto& plane : planes)
				{
					if (plane.distanceToPoint(point) < 0) return false;
				}
				return true;
			}

			bool containsAABB(const AABB& box) const;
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
			return ((size_t)p.x * 73856093) ^ ((size_t)p.y * 19349663) ^ ((size_t)p.z * 83492791);
		}
	};

	template<>
	struct hash<VoxelEngine::Core::ChunkPos>
	{
		size_t operator()(const VoxelEngine::Core::ChunkPos& p) const
		{
			return ((size_t)p.x * 73856093) ^ ((size_t)p.y * 19349663) ^ ((size_t)p.z * 83492791);
		}
	};
}