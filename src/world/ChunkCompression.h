#pragma once
#include "EngineMath.h"
#include <memory>
#include <vector>
#include <unordered_map>
#include <cstring>

namespace VoxelEngine
{

	namespace Core
	{

		// Forward delcaration
		using VoxelType = uint16_t;

		// ============================================================================
		// Compression Format Types
		// ============================================================================

		enum class CompressionFormat : uint8_t
		{
			UNCOMPRESSED = 0,    // Raw data
			UNIFORM = 1,         // Single voxel type throughout chunk
			PALETTE_4BIT = 2,    // Up to 16 unique types, 4 bits per voxel
			PALETTE_8BIT = 3,    // Up to 256 unique types, 8 bits per voxel
			RLE_16BIT = 4,       // Run-length encoding with 16-bit runs
			RLE_32BIT = 5,       // Run-length encoding with 32-bit runs
			HYBRID = 6           // Combination of techniques
		};

		// ============================================================================
		// Compressed Data Structure
		// ============================================================================

		struct CompressedData
		{
			CompressionFormat format;
			uint32_t originalSize;           // Original data size in bytes
			uint32_t compressedSize;         // Compressed data size in bytes
			uint32_t checksum;               // Data integrity checksum
			std::unique_ptr<uint8_t[]> data; // Compressed data buffer

			CompressedData() : format(CompressionFormat::UNCOMPRESSED),
				originalSize(0), compressedSize(0), checksum(0)
			{
			}
		};

		// ============================================================================
		// Compression Analytics
		// ============================================================================

		struct CompressionStats
		{
			uint32_t uniqueVoxelCount = 0;      // Number of unique voxel types
			uint32_t maxRunLength = 0;          // Longest sequence of identical voxels
			uint32_t totalRuns = 0;             // Total number of runs
			float uniformityRatio = 0.0f;       // Ratio of most common voxel
			VoxelType mostCommonVoxel = 0;      // Most frequently occurring voxel
			uint32_t mostCommonCount = 0;       // Count of most common voxel

			// Estimated compression sizes for different formats
			uint32_t estimatedPalette4Bit = 0;
			uint32_t estimatedPalette8Bit = 0;
			uint32_t estimatedRLE16Bit = 0;
			uint32_t estimatedRLE32Bit = 0;
		};

		// ============================================================================
		// Chunk Compression System
		// ============================================================================

		class ChunkCompressor
		{
		public:
			// ========== Analysis Methods ==========

			// Analyze chunk data to determine optimal compression strategy
			static CompressionStats analyzeChunk(const VoxelType* voxelData, size_t voxelCount);

			// Select optimal compression format based on analysis
			static CompressionFormat selectOptimalFormat(const CompressionStats& stats);

			// ========== Compression Methods ==========

			// Compress chunk data using specified format
			static std::unique_ptr<CompressedData> compress(
				const VoxelType* voxelData,
				size_t voxelCount,
				CompressionFormat format = CompressionFormat::UNCOMPRESSED
			);

			// Compress with automatic format selection
			static std::unique_ptr<CompressedData> compressOptimal(
				const VoxelType* voxelData,
				size_t voxelCount
			);

			// ========== Decompression Methods ==========

			// Decompress data back to voxel array
			static bool decompress(
				const CompressedData& compressed,
				VoxelType* outputBuffer,
				size_t bufferSize
			);

			// ========== Utility Methods ==========

			// Calculate compression ratio (compressed size / original size)
			static float getCompressionRatio(const CompressedData& compressed);

			// Verify data integrity
			static bool verifyIntegrity(const CompressedData& compressed);

			// Get memory usage of compressed data
			static size_t getMemoryUsage(const CompressedData& compressed);

		private:
			// ========== Format-Specific Compression ==========

			static std::unique_ptr<CompressedData> compressUniform(
				const VoxelType* voxelData,
				size_t voxelCount,
				VoxelType uniformValue
			);

			static std::unique_ptr<CompressedData> compressPalette4Bit(
				const VoxelType* voxelData,
				size_t voxelCount,
				const std::vector<VoxelType>& palette
			);

			static std::unique_ptr<CompressedData> compressPalette8Bit(
				const VoxelType* voxelData,
				size_t voxelCount,
				const std::vector<VoxelType>& palette
			);

			static std::unique_ptr<CompressedData> compressRLE16Bit(
				const VoxelType* voxelData,
				size_t voxelCount
			);

			static std::unique_ptr<CompressedData> compressRLE32Bit(
				const VoxelType* voxelData,
				size_t voxelCount
			);

			static std::unique_ptr<CompressedData> compressHybrid(
				const VoxelType* voxelData,
				size_t voxelCount
			);

			// ========== Format-Specific Decompression ==========

			static bool decompressUniform(
				const CompressedData& compressed,
				VoxelType* outputBuffer,
				size_t bufferSize
			);

			static bool decompressPalette4Bit(
				const CompressedData& compressed,
				VoxelType* outputBuffer,
				size_t bufferSize
			);

			static bool decompressPalette8Bit(
				const CompressedData& compressed,
				VoxelType* outputBuffer,
				size_t bufferSize
			);

			static bool decompressRLE16Bit(
				const CompressedData& compressed,
				VoxelType* outputBuffer,
				size_t bufferSize
			);

			static bool decompressRLE32Bit(
				const CompressedData& compressed,
				VoxelType* outputBuffer,
				size_t bufferSize
			);

			static bool decompressHybrid(
				const CompressedData& compressed,
				VoxelType* outputBuffer,
				size_t bufferSize
			);

			// ========== Utility Functions ==========

			// Calculate CRC32 checksum
			static uint32_t calculateChecksum(const void* data, size_t size);

			// Pack 4-bit values into bytes
			static void pack4BitValues(const uint8_t* input, uint8_t* output, size_t count);
			static void unpack4BitValues(const uint8_t* input, uint8_t* output, size_t count);

			// Build optimal palette for given voxel data
			static std::vector<VoxelType> buildPalette(
				const VoxelType* voxelData,
				size_t voxelCount,
				size_t maxPaletteSize
			);

			// convert voxel data to palette indices
			static std::vector<uint8_t> convertToPaletteIndices(
				const VoxelType* voxelData,
				size_t voxelCount,
				const std::vector<VoxelType>& palette
			);
		};

		// ============================================================================
		// RLE Structures
		// ============================================================================

		struct RLEEntry16
		{
			VoxelType voxelType;
			uint16_t runLength;
		};

		struct RLEEntry32
		{
			VoxelType voxelType;
			uint32_t runLength;
		};

		// ============================================================================
		// Compression Configuration
		// ============================================================================

		struct CompressionConfig
		{
			// Thresholds for format selection
			float uniformThreshold = 0.95f;        // 95% same voxel = uniform
			float palette4BitThreshold = 0.7f;     // 70% compression = use 4-bit palette
			float palette8BitThreshold = 0.5f;     // 50% compression = use 8-bit palette
			float rleThreshold = 0.6f;             // 60% compression = use RLE

			// Memory limits
			size_t maxPaletteSize4Bit = 16;
			size_t maxPaletteSize8Bit = 256;
			size_t maxRLEEntries = 8192;

			// Performance tuning
			bool enableHybridCompression = true;
			bool enableIntegrityChecks = true;
			bool preferSpeedOverRatio = false;     // Favor faster compression over better ratios
		};

		// Global compression configuration
		extern CompressionConfig g_compressionConfig;

	} // namespace Core

} // namespace VoxelEngine