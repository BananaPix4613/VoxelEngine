#include "EngineMath.h"
#include <cassert>
#include <algorithm>
#include <cstring>

// SIMD includes
#if defined(_VSC_VER)
#include <intrin.h>
#define SIMD_AVAILABLE defined(__SSE__)
#elif defined(__GNUC__) || defined(__clang__)
#if defined(__SSE__)
#include <xmmintrin.h>
#include <emmintrin.h>
#if defined(__SSE3__)
#include <pmmintrin.h>
#endif
#if defined(__SSE4_1__)
#include <smmintrin.h>
#endif
#define SIMD_AVAILABLE 1
#else
#define SIMD_AVAILABLE 0
#endif
#else
#define SIMD_AVAILABLE 0
#endif

namespace VoxelEngine
{

	namespace Core
	{

		// ============================================================================
		// Mat4 Static Methods
		// ============================================================================

		Mat4 Mat4::identity()
		{
			Mat4 result;
			std::memset(result.m, 0, sizeof(result.m));

			// Column-major identity matrix
			result.m[0] = 1.0f;   // [0][0]
			result.m[5] = 1.0f;   // [1][1]
			result.m[10] = 1.0f;  // [2][2]
			result.m[15] = 1.0f;  // [3][3]

			return result;
		}

		Mat4 Mat4::orthographic(float left, float right, float bottom, float top, float near, float far)
		{
			Mat4 result = identity();

			const float rl = right - left;
			const float tb = top - bottom;
			const float fn = far - near;

			assert(rl != 0.0f && tb != 0.0f && fn != 0.0f);

			// Orthographic projection matrix (column-major)
			result.m[0] = 2.0f / rl;                    // Scale X
			result.m[5] = 2.0f / tb;                    // Scale Y
			result.m[10] = -2.0f / fn;                  // Scale Z (negative for right-handed)

			result.m[12] = -(right + left) / rl;        // Translate X
			result.m[13] = -(top + bottom) / tb;        // Translate Y
			result.m[14] = -(far + near) / fn;          // Translate Z

			return result;
		}

		Mat4 Mat4::lookAt(const Vec3& eye, const Vec3& center, const Vec3& up)
		{
			// Calculate forward vector (from eye to center)
			Vec3 f = center - eye;
			const float f_len = f.length();
			assert(f_len > 0.0f);
			f = f * (1.0f / f_len); // Normalize

			// Calculate right vector
			Vec3 s = f.cross(up);
			const float s_len = s.length();
			assert(s_len > 0.0f);
			s = s * (1.0f / s_len); // Normalize

			// Calculate up vector
			Vec3 u = s.cross(f);

			Mat4 result = identity();

			// Build view matrix (column-major)
			result.m[0] = s.x;      result.m[4] = s.y;      result.m[8] = s.z;      result.m[12] = -s.dot(eye);
			result.m[1] = u.x;      result.m[5] = u.y;      result.m[9] = u.z;      result.m[13] = -u.dot(eye);
			result.m[2] = -f.x;     result.m[6] = -f.y;     result.m[10] = -f.z;    result.m[14] = f.dot(eye);
			result.m[3] = 0.0f;     result.m[7] = 0.0f;     result.m[11] = 0.0f;    result.m[15] = 1.0f;

			return result;
		}

		Mat4 Mat4::translate(const Vec3& v)
		{
			Mat4 result = identity();
			result.m[12] = v.x;
			result.m[13] = v.y;
			result.m[14] = v.z;
			return result;
		}

		Mat4 Mat4::scale(const Vec3& v)
		{
			Mat4 result = identity();
			result.m[0] = v.x;
			result.m[5] = v.y;
			result.m[10] = v.z;
			return result;
		}

		// ============================================================================
		// Mat4 Operations
		// ============================================================================

		Mat4 Mat4::operator*(const Mat4& other) const
		{
			Mat4 result;

#if SIMD_AVAILABLE
			// SIMD optimized matrix multiplication
			const __m128* a_cols = reinterpret_cast<const __m128*>(m);
			const __m128* b_cols = reinterpret_cast<const __m128*>(other.m);
			__m128* result_cols = reinterpret_cast<__m128*>(result.m);

			for (int i = 0; i < 4; ++i)
			{
				__m128 b_col = b_cols[i];

				__m128 result_col = _mm_mul_ps(_mm_shuffle_ps(b_col, b_col, _MM_SHUFFLE(0, 0, 0, 0)), a_cols[0]);
				result_col = _mm_add_ps(result_col, _mm_mul_ps(_mm_shuffle_ps(b_col, b_col, _MM_SHUFFLE(1, 1, 1, 1)), a_cols[1]));
				result_col = _mm_add_ps(result_col, _mm_mul_ps(_mm_shuffle_ps(b_col, b_col, _MM_SHUFFLE(2, 2, 2, 2)), a_cols[2]));
				result_col = _mm_add_ps(result_col, _mm_mul_ps(_mm_shuffle_ps(b_col, b_col, _MM_SHUFFLE(3, 3, 3, 3)), a_cols[3]));

				result_cols[i] = result_col;
			}
#else
			// Standard matrix multiplication (column-major)
			for (int col = 0; col < 4; ++col)
			{
				for (int row = 0; row < 4; ++row)
				{
					result.m[col * 4 + row] =
						m[0 * 4 + row] * other.m[col * 4 + 0] +
						m[1 * 4 + row] * other.m[col * 4 + 1] +
						m[2 * 4 + row] * other.m[col * 4 + 2] +
						m[3 * 4 + row] * other.m[col * 4 + 3];
				}
			}
#endif

			return result;
		}

		Vec4 Mat4::operator*(const Vec4& v) const
		{
#if SIMD_AVAILABLE
			// SIMD optimized matrix-vector multiplication
			const __m128* mat_cols = reinterpret_cast<const __m128*>(m);
			__m128 vec = _mm_set_ps(v.w, v.z, v.y, v.x);

			__m128 result_vec = _mm_mul_ps(mat_cols[0], _mm_shuffle_ps(vec, vec, _MM_SHUFFLE(0, 0, 0, 0)));
			result_vec = _mm_add_ps(result_vec, _mm_mul_ps(mat_cols[1], _mm_shuffle_ps(vec, vec, _MM_SHUFFLE(1, 1, 1, 1))));
			result_vec = _mm_add_ps(result_vec, _mm_mul_ps(mat_cols[2], _mm_shuffle_ps(vec, vec, _MM_SHUFFLE(2, 2, 2, 2))));
			result_vec = _mm_add_ps(result_vec, _mm_mul_ps(mat_cols[3], _mm_shuffle_ps(vec, vec, _MM_SHUFFLE(3, 3, 3, 3))));

			Vec4 result;
			_mm_storeu_ps(reinterpret_cast<float*>(&result), result_vec);
			return result;
#else
			// Standard matrix-vector multiplication
			return Vec4(
				m[0] * v.x + m[4] * v.y + m[8] * v.z + m[12] * v.w,
				m[1] * v.x + m[5] * v.y + m[9] * v.z + m[13] * v.w,
				m[2] * v.x + m[6] * v.y + m[10] * v.z + m[14] * v.w,
				m[3] * v.x + m[7] * v.y + m[11] * v.z + m[15] * v.w
			);
#endif
		}

		Mat4 Mat4::transpose() const
		{
			Mat4 result;

#if SIMD_AVAILABLE
			// SIMD optimized transpose
			__m128 row0 = _mm_loadu_ps(&m[0]);   // Column 0
			__m128 row1 = _mm_loadu_ps(&m[4]);   // Column 1
			__m128 row2 = _mm_loadu_ps(&m[8]);   // Column 2
			__m128 row3 = _mm_loadu_ps(&m[12]);  // Column 3

			__m128 tmp0 = _mm_unpacklo_ps(row0, row1); // [m0, m4, m1, m5]
			__m128 tmp1 = _mm_unpackhi_ps(row0, row1); // [m2, m6, m3, m7]
			__m128 tmp2 = _mm_unpacklo_ps(row2, row3); // [m8, m12, m9, m13]
			__m128 tmp3 = _mm_unpackhi_ps(row2, row3); // [m10, m14, m11, m15]

			_mm_storeu_ps(&result.m[0], _mm_movelh_ps(tmp0, tmp2));  // [m0, m4, m8, m12]
			_mm_storeu_ps(&result.m[4], _mm_movehl_ps(tmp2, tmp0));  // [m1, m5, m9, m13]
			_mm_storeu_ps(&result.m[8], _mm_movelh_ps(tmp1, tmp3));  // [m2, m6, m10, m14]
			_mm_storeu_ps(&result.m[12], _mm_movehl_ps(tmp3, tmp1)); // [m3, m7, m11, m15]
#else
			// Standard transpose
			for (int i = 0; i < 4; ++i)
			{
				for (int j = 0; j < 4; ++j)
				{
					result.m[j * 4 + i] = m[i * 4 + j];
				}
			}
#endif

			return result;
		}

		Mat4 Mat4::inverse() const
		{
			// Optimized inverse for view matrices (orthogonal rotation + translation)
			// This assumes the matrix is a rigid body transformation

			Mat4 result;

			// Extract and transpose the rotation part (upper-left 3x3)
			result.m[0] = m[0];  result.m[4] = m[1];  result.m[8] = m[2];  // Row 0 -> Column 0
			result.m[1] = m[4];  result.m[5] = m[5];  result.m[9] = m[6];  // Row 1 -> Column 1
			result.m[2] = m[8];  result.m[6] = m[9];  result.m[10] = m[10]; // Row 2 -> Column 2

			// Compute inverse translation: -R^T * t
			const Vec3 translation(m[12], m[13], m[14]);
			result.m[12] = -(result.m[0] * translation.x + result.m[4] * translation.y + result.m[8] * translation.z);
			result.m[13] = -(result.m[1] * translation.x + result.m[5] * translation.y + result.m[9] * translation.z);
			result.m[14] = -(result.m[2] * translation.x + result.m[6] * translation.y + result.m[10] * translation.z);

			// Bottom row
			result.m[3] = 0.0f;  result.m[7] = 0.0f;  result.m[11] = 0.0f;  result.m[15] = 1.0f;

			return result;
		}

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
				Vec3 positive_vertex;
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