#pragma once
#include <cstdint>
#include <glm/glm.hpp>
#include <vector>
#include <algorithm>

namespace VoxelEngine
{

	namespace FastVoxel
	{

		// Packed Face Format - 64-bit representation for ultra-fast processing

		// Face axis enumeration matching standard voxel face directions
		enum FaceAxis : uint8_t
		{
			AXIS_NEG_X = 0,  // Left
			AXIS_POS_X = 1,  // Right
			AXIS_NEG_Y = 2,  // Bottom
			AXIS_POS_Y = 3,  // Top
			AXIS_NEG_Z = 4,  // Back
			AXIS_POS_Z = 5,  // Front
			AXIS_COUNT = 6
		};

		// 64-bit packed face format:
		// [8:axis][8:band][8:posY][8:posX][32:ARGB]
		// This layout enabled fast sorting and compatibility checking
		struct PackedFace
		{
			uint64_t data;

			// Constructors
			PackedFace() : data(0) {}

			PackedFace(uint8_t axis, uint8_t band, uint8_t posY, uint8_t posX, uint32_t argb)
			{
				pack(axis, band, posY, posX, argb);
			}

			// Packing method - combines all components into 64-bit value
			inline void pack(uint8_t axis, uint8_t band, uint8_t posY, uint8_t posX, uint32_t argb)
			{
				data = (static_cast<uint64_t>(axis) << 56) |
					(static_cast<uint64_t>(band) << 48) |
					(static_cast<uint64_t>(posY) << 40) |
					(static_cast<uint64_t>(posX) << 32) |
					static_cast<uint64_t>(argb);
			}

			// Unpacking accessors - extract individual components
			inline uint8_t getAxis() const { return static_cast<uint8_t>(data >> 56); }
			inline uint8_t getBand() const { return static_cast<uint8_t>((data >> 48) & 0xFF); }
			inline uint8_t getPosY() const { return static_cast<uint8_t>((data >> 40) & 0xFF); }
			inline uint8_t getPosX() const { return static_cast<uint8_t>((data >> 32) & 0xFF); }
			inline uint32_t getARGB() const { return static_cast<uint32_t>(data & 0xFFFFFFFF); }

			// Color component extraction
			inline uint8_t getAlpha() const { return static_cast<uint8_t>((data >> 24) & 0xFF); }
			inline uint8_t getRed() const { return static_cast<uint8_t>((data >> 16) & 0xFF); }
			inline uint8_t getGreen() const { return static_cast<uint8_t>((data >> 8) & 0xFF); }
			inline uint8_t getBlue() const { return static_cast<uint8_t>(data & 0xFF); }

			// Fast compatibility check for greedy meshing
			// Two faces are compatible if they:
			// 1. Share the same axis, band, and Y position
			// 2. Are adjacent in X position
			// 3. Have the same color

			// Single-operation compatibility key
			// Masks out posX (bits 32-39) to get axis|band|posY|color
			inline uint64_t getCompatibilityKey() const
			{
				return data & 0xFFFFFF00FFFFFFFF; // Everything except posX
			}

			inline bool isCompatibleHorizontal(const PackedFace& other) const
			{
				return (getCompatibilityKey() == other.getCompatibilityKey()) &&
					(getPosX() + 1 == other.getPosX());
			}

			inline bool isCompatibleVertical(const PackedFace& other) const
			{
				// Check axis, band match (upper 16 bits)
				if ((data >> 48) != (other.data >> 48)) return false;

				// Check X position matches
				if (getPosX() != other.getPosX()) return false;

				// Check Y adjacency
				if (getPosY() + 1 != other.getPosY()) return false;

				// Check color match
				return getARGB() == other.getARGB();
			}

			// Comparison operator for sorting
			inline bool operator<(const PackedFace& other) const { return data < other.data; }
			inline bool operator==(const PackedFace& other) const { return data == other.data; }
		};

		// Face Batch - Collection of faces for processing

		class FaceBatch
		{
		private:
			std::vector<PackedFace> faces;
			bool sorted = false;

		public:
			// Reserve capacity for expected face count
			void reserve(size_t capacity) { faces.reserve(capacity); }

			// Add face to batch
			inline void addFace(const PackedFace& face)
			{
				faces.push_back(face);
				sorted = false;
			}

			// Batch add with move semantics
			void addFaces(std::vector<PackedFace>&& newFaces)
			{
				if (faces.empty())
				{
					faces = std::move(newFaces);
				}
				else
				{
					faces.insert(faces.end(),
								 std::make_move_iterator(newFaces.begin()),
								 std::make_move_iterator(newFaces.end()));
				}
				sorted = false;
			}

			// Faster SIMD sort of O(n) for fixed-size keys
			void radixSort()
			{
				if (faces.size() < 2)
				{
					sorted = true;
					return;
				}

				const size_t n = faces.size();
				std::vector<PackedFace> temp(n);

				// Sort by each byte, starting from least significant
				// We process all 8 bytes of the uint64_t
				for (int byte = 0; byte < 8; ++byte)
				{
					int count[256] = { 0 };

					// Count occurrences of each byte value
					for (const auto& face : faces)
					{
						uint8_t b = (face.data >> (byte * 8)) & 0xFF;
						count[b]++;
					}

					// Compute prefix sums (cumulative counts)
					for (int i = 1; i < 256; ++i)
					{
						count[i] += count[i - 1];
					}

					// Place elements in sorted order
					// Go backwards to maintain stability
					for (int i = n - 1; i >= 0; --i)
					{
						uint8_t b = (faces[i].data >> (byte * 8)) & 0xFF;
						temp[--count[b]] = faces[i];
					}

					// Swap buffers
					std::swap(faces, temp);
				}

				sorted = true;
			}

			// Sort that auto-selects best algorithm
			void sortOptimal()
			{
				if (sorted || faces.empty()) return;

				// For small arrays, std::sort is faster due to lower overhead
				if (faces.size() < 1000)
				{
					std::sort(faces.begin(), faces.end());
				}
				else
				{
					// For large arrays, radix sort wins
					radixSort();
				}

				sorted = true;
			}

			// Clear batch
			void clear()
			{
				faces.clear();
				sorted = false;
			}

			// Accessors
			const std::vector<PackedFace>& getFaces() const { return faces; }
			std::vector<PackedFace>& getFaces() { return faces; }
			size_t size() const { return faces.size(); }
			bool empty() const { return faces.empty(); }
			bool isSorted() const { return sorted; }

			// Direct access
			const PackedFace& operator[](size_t idx) const { return faces[idx]; }
			PackedFace& operator[](size_t idx) { return faces[idx]; }

			// Iterators
			auto begin() { return faces.begin(); }
			auto end() { return faces.end(); }
			auto begin() const { return faces.begin(); }
			auto end() const { return faces.end(); }
		};

		// Greedy Quad - Result of merging compatible faces

		struct GreedyQuad
		{
			uint8_t axis;
			uint8_t band;
			uint8_t startX, startY;
			uint8_t width, height;
			uint32_t argb;

			// Convert to world space position
			glm::vec3 getWorldPos(float bandScale = 1.0f) const
			{
				glm::vec3 pos(0.0f);

				switch (axis)
				{
					case AXIS_NEG_X:
					case AXIS_POS_X:
						pos.x = band * bandScale;
						pos.y = startY;
						pos.z = startX;
						break;
					case AXIS_NEG_Y:
					case AXIS_POS_Y:
						pos.y = band * bandScale;
						pos.x = startX;
						pos.z = startY;
						break;
					case AXIS_NEG_Z:
					case AXIS_POS_Z:
						pos.z = band * bandScale;
						pos.x = startX;
						pos.y = startY;
						break;
				}

				return pos;
			}

			// Get normal vector for this face
			glm::vec3 getNormal() const
			{
				static const glm::vec3 normals[6] = {
					glm::vec3(-1, 0, 0), // NEG_X
					glm::vec3(1, 0, 0),  // POS_X
					glm::vec3(0,-1, 0),  // NEG_Y
					glm::vec3(0, 1, 0),  // POS_Y
					glm::vec3(0, 0,-1),  // NEG_Z
					glm::vec3(0, 0, 1)   // POS_Z
				};
				return normals[axis];
			}

			// Calculate surface area for statistics
			uint32_t getArea() const { return width * height; }
		};

	} // namespace FastVoxel

} // namespace VoxelEngine