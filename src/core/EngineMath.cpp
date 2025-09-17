#include "EngineMath.h"
#include <cassert>
#include <algorithm>
#include <cstring>

namespace VoxelEngine
{

	namespace Core
	{

		// ============================================================================
		// Frustum Culling
		// ============================================================================

		bool Frustum::containsAABB(const AABB& box) const
		{
			// Test AABB against all 6 frustum planes with early-out optimization
			// Uses the separating axis theorem for efficient culling

			for (const auto& plane : planes)
			{
				// Find the positive vertex (furthest along plane normal direction)
				glm::vec3 positive_vertex;
				positive_vertex.x = (plane.normal.x >= 0.0f) ? box.max.x : box.min.x;
				positive_vertex.y = (plane.normal.y >= 0.0f) ? box.max.y : box.min.y;
				positive_vertex.z = (plane.normal.z >= 0.0f) ? box.max.z : box.min.z;

				// If positive vertex is outside plane, entire AABB is outside
				if (plane.distanceToPoint(positive_vertex) < 0.0f)
				{
					return false; // Early exit - AABB is completely outside frustum
				}
			}

			// AABB is either inside or intersecting the frustum
			return true;
		}

	} // namespace Core

} // namespace VoxelEngine