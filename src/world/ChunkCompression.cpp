#include "ChunkCompression.h"
#include <algorithm>
#include <unordered_map>
#include <cassert>
#include <cstring>

namespace VoxelEngine
{

	namespace Core
	{

		// Global compression configuration
		CompressionConfig g_compressionConfig;

		// ============================================================================
		// CRC32 Table for Checksum Calculation
		// ============================================================================

		static const uint32_t CRC32_TABLE[256] = {
			0x00000000, 0x77073096, 0xEE0E612C, 0x990951BA, 0x076DC419, 0x706AF48F,
			0xE963A535, 0x9E6495A3, 0x0EDB8832, 0x79DCB8A4, 0xE0D5E91E, 0x97D2D988,
			0x09B64C2B, 0x7EB17CBD, 0xE7B82D07, 0x90BF1D91, 0x1DB71064, 0x6AB020F2,
			0xF3B97148, 0x84BE41DE, 0x1ADAD47D, 0x6DDDE4EB, 0xF4D4B551, 0x83D385C7,
			0x136C9856, 0x646BA8C0, 0xFD62F97A, 0x8A65C9EC, 0x14015C4F, 0x63066CD9,
			0xFA0F3D63, 0x8D080DF5, 0x3B6E20C8, 0x4C69105E, 0xD56041E4, 0xA2677172,
			0x3C03E4D1, 0x4B04D447, 0xD20D85FD, 0xA50AB56B, 0x35B5A8FA, 0x42B2986C,
			0xDBBBC9D6, 0xACBCF940, 0x32D86CE3, 0x45DF5C75, 0xDCD60DCF, 0xABD13D59,
			0x26D930AC, 0x51DE003A, 0xC8D75180, 0xBFD06116, 0x21B4F4B5, 0x56B3C423,
			0xCFBA9599, 0xB8BDA50F, 0x2802B89E, 0x5F058808, 0xC60CD9B2, 0xB10BE924,
			0x2F6F7C87, 0x58684C11, 0xC1611DAB, 0xB6662D3D, 0x76DC4190, 0x01DB7106,
			0x98D220BC, 0xEFD5102A, 0x71B18589, 0x06B6B51F, 0x9FBFE4A5, 0xE8B8D433,
			0x7807C9A2, 0x0F00F934, 0x9609A88E, 0xE10E9818, 0x7F6A0DBB, 0x086D3D2D,
			0x91646C97, 0xE6635C01, 0x6B6B51F4, 0x1C6C6162, 0x856530D8, 0xF262004E,
			0x6C0695ED, 0x1B01A57B, 0x8208F4C1, 0xF50FC457, 0x65B0D9C6, 0x12B7E950,
			0x8BBEB8EA, 0xFCB9887C, 0x62DD1DDF, 0x15DA2D49, 0x8CD37CF3, 0xFBD44C65,
			0x4DB26158, 0x3AB551CE, 0xA3BC0074, 0xD4BB30E2, 0x4ADFA541, 0x3DD895D7,
			0xA4D1C46D, 0xD3D6F4FB, 0x4369E96A, 0x346ED9FC, 0xAD678846, 0xDA60B8D0,
			0x44042D73, 0x33031DE5, 0xAA0A4C5F, 0xDD0D7CC9, 0x5005713C, 0x270241AA,
			0xBE0B1010, 0xC90C2086, 0x5768B525, 0x206F85B3, 0xB966D409, 0xCE61E49F,
			0x5EDEF90E, 0x29D9C998, 0xB0D09822, 0xC7D7A8B4, 0x59B33D17, 0x2EB40D81,
			0xB7BD5C3B, 0xC0BA6CAD, 0xEDB88320, 0x9ABFB3B6, 0x03B6E20C, 0x74B1D29A,
			0xEAD54739, 0x9DD277AF, 0x04DB2615, 0x73DC1683, 0xE3630B12, 0x94643B84,
			0x0D6D6A3E, 0x7A6A5AA8, 0xE40ECF0B, 0x9309FF9D, 0x0A00AE27, 0x7D079EB1,
			0xF00F9344, 0x8708A3D2, 0x1E01F268, 0x6906C2FE, 0xF762575D, 0x806567CB,
			0x196C3671, 0x6E6B06E7, 0xFED41B76, 0x89D32BE0, 0x10DA7A5A, 0x67DD4ACC,
			0xF9B9DF6F, 0x8EBEEFF9, 0x17B7BE43, 0x60B08ED5, 0xD6D6A3E8, 0xA1D1937E,
			0x38D8C2C4, 0x4FDFF252, 0xD1BB67F1, 0xA6BC5767, 0x3FB506DD, 0x48B2364B,
			0xD80D2BDA, 0xAF0A1B4C, 0x36034AF6, 0x41047A60, 0xDF60EFC3, 0xA867DF55,
			0x316E8EEF, 0x4669BE79, 0xCB61B38C, 0xBC66831A, 0x256FD2A0, 0x5268E236,
			0xCC0C7795, 0xBB0B4703, 0x220216B9, 0x5505262F, 0xC5BA3BBE, 0xB2BD0B28,
			0x2BB45A92, 0x5CB36A04, 0xC2D7FFA7, 0xB5D0CF31, 0x2CD99E8B, 0x5BDEAE1D,
			0x9B64C2B0, 0xEC63F226, 0x756AA39C, 0x026D930A, 0x9C0906A9, 0xEB0E363F,
			0x72076785, 0x05005713, 0x95BF4A82, 0xE2B87A14, 0x7BB12BAE, 0x0CB61B38,
			0x92D28E9B, 0xE5D5BE0D, 0x7CDCEFB7, 0x0BDBDF21, 0x86D3D2D4, 0xF1D4E242,
			0x68DDB3F8, 0x1FDA836E, 0x81BE16CD, 0xF6B9265B, 0x6FB077E1, 0x18B74777,
			0x88085AE6, 0xFF0F6A70, 0x66063BCA, 0x11010B5C, 0x8F659EFF, 0xF862AE69,
			0x616BFFD3, 0x166CCF45, 0xA00AE278, 0xD70DD2EE, 0x4E048354, 0x3903B3C2,
			0xA7672661, 0xD06016F7, 0x4969474D, 0x3E6E77DB, 0xAED16A4A, 0xD9D65ADC,
			0x40DF0B66, 0x37D83BF0, 0xA9BCAE53, 0xDEBB9EC5, 0x47B2CF7F, 0x30B5FFE9,
			0xBDBDF21C, 0xCABAC28A, 0x53B39330, 0x24B4A3A6, 0xBAD03605, 0xCDD70693,
			0x54DE5729, 0x23D967BF, 0xB3667A2E, 0xC4614AB8, 0x5D681B02, 0x2A6F2B94,
			0xB40BBE37, 0xC30C8EA1, 0x5A05DF1B, 0x2D02EF8D
		};

		// ============================================================================
		// Utility Functions
		// ============================================================================

		uint32_t ChunkCompressor::calculateChecksum(const void* data, size_t size)
		{
			uint32_t crc = 0xFFFFFFFF;
			const uint8_t* bytes = static_cast<const uint8_t*>(data);

			for (size_t i = 0; i < size; ++i)
			{
				crc = CRC32_TABLE[(crc ^ bytes[i]) & 0xFF] ^ (crc >> 8);
			}

			return crc ^ 0xFFFFFFFF;
		}

		void ChunkCompressor::pack4BitValues(const uint8_t* input, uint8_t* output, size_t count)
		{
			for (size_t i = 0; i < count; i += 2)
			{
				uint8_t packed = (input[i] & 0x0F);
				if (i + 1 < count)
				{
					packed |= (input[i + 1] & 0x0F) << 4;
				}
				output[i / 2] = packed;
			}
		}

		void ChunkCompressor::unpack4BitValues(const uint8_t* input, uint8_t* output, size_t count)
		{
			for (size_t i = 0; i < count; i += 2)
			{
				uint8_t packed = input[i / 2];
				output[i] = packed & 0x0F;
				if (i + 1 < count)
				{
					output[i + 1] = (packed >> 4) & 0x0F;
				}
			}
		}

		std::vector<VoxelType> ChunkCompressor::buildPalette(
			const VoxelType* voxelData,
			size_t voxelCount,
			size_t maxPaletteSize)
		{
			// Count frequency of each voxel type
			std::unordered_map<VoxelType, uint32_t> frequency;
			for (size_t i = 0; i < voxelCount; ++i)
			{
				frequency[voxelData[i]]++;
			}

			// Convert to vector and sort by frequency (most common first)
			std::vector<std::pair<VoxelType, uint32_t>> sorted;
			sorted.reserve(frequency.size());
			for (const auto& pair : frequency)
			{
				sorted.emplace_back(pair.first, pair.second);
			}

			std::sort(sorted.begin(), sorted.end(),
					  [](const auto& a, const auto& b) { return a.second > b.second; });

			// Build palette with most common types
			std::vector<VoxelType> palette;
			palette.reserve(std::min(sorted.size(), maxPaletteSize));

			for (size_t i = 0; i < std::min(sorted.size(), maxPaletteSize); ++i)
			{
				palette.push_back(sorted[i].first);
			}

			return palette;
		}

		std::vector<uint8_t> ChunkCompressor::convertToPaletteIndices(
			const VoxelType* voxelData,
			size_t voxelCount,
			const std::vector<VoxelType>& palette)
		{
			// Build lookup map for fast palette index finding
			std::unordered_map<VoxelType, uint8_t> paletteMap;
			for (size_t i = 0; i < palette.size(); ++i)
			{
				paletteMap[palette[i]] = static_cast<uint8_t>(i);
			}

			std::vector<uint8_t> indices;
			indices.reserve(voxelCount);

			for (size_t i = 0; i < voxelCount; ++i)
			{
				auto it = paletteMap.find(voxelData[i]);
				if (it != paletteMap.end())
				{
					indices.push_back(it->second);
				}
				else
				{
					// Voxel not in palette - use closest or default
					indices.push_back(0);
				}
			}

			return indices;
		}

		// ============================================================================
		// Analysis Methods
		// ============================================================================

		CompressionStats ChunkCompressor::analyzeChunk(const VoxelType* voxelData, size_t voxelCount)
		{
			CompressionStats stats;

			if (voxelCount == 0)
				return stats;

			// Count unique voxel types and their frequencies
			std::unordered_map<VoxelType, uint32_t> frequency;
			for (size_t i = 0; i < voxelCount; ++i)
			{
				frequency[voxelData[i]]++;
			}

			stats.uniqueVoxelCount = static_cast<uint32_t>(frequency.size());

			// Find most common voxel
			for (const auto& pair : frequency)
			{
				if (pair.second > stats.mostCommonCount)
				{
					stats.mostCommonCount = pair.second;
					stats.mostCommonVoxel = pair.first;
				}
			}

			stats.uniformityRatio = static_cast<float>(stats.mostCommonCount) / voxelCount;

			// Analyze run lengths for RLE compression
			uint32_t currentRun = 1;
			VoxelType currentVoxel = voxelData[0];

			for (size_t i = 1; i < voxelCount; ++i)
			{
				if (voxelData[i] == currentVoxel)
				{
					currentRun++;
				}
				else
				{
					stats.maxRunLength = std::max(stats.maxRunLength, currentRun);
					stats.totalRuns++;
					currentRun = 1;
					currentVoxel = voxelData[i];
				}
			}
			stats.maxRunLength = std::max(stats.maxRunLength, currentRun);
			stats.totalRuns++;

			// Estimate compression sizes
			const size_t originalSize = voxelCount * sizeof(VoxelType);

			// Palette 4-bit: palette + packed indices
			if (stats.uniqueVoxelCount <= 16)
			{
				stats.estimatedPalette4Bit = static_cast<uint32_t>(
					stats.uniqueVoxelCount * sizeof(VoxelType) + // Palette
					(voxelCount + 1) / 2                         // Packed 4-bit indices
					);
			}
			else
			{
				stats.estimatedPalette4Bit = static_cast<uint32_t>(originalSize); // No savings
			}

			// Palette 8-bit: palette + indices
			if (stats.uniqueVoxelCount <= 256)
			{
				stats.estimatedPalette8Bit = static_cast<uint32_t>(
					stats.uniqueVoxelCount * sizeof(VoxelType) + // Palette
					voxelCount                                   // 8-bit indices
					);
			}
			else
			{
				stats.estimatedPalette8Bit = static_cast<uint32_t>(originalSize);
			}

			// RLE 16-bit: run entries
			stats.estimatedRLE16Bit = stats.totalRuns * sizeof(RLEEntry16);

			// RLE 32-bit: run entries
			stats.estimatedRLE32Bit = stats.totalRuns * sizeof(RLEEntry32);

			return stats;
		}

		CompressionFormat ChunkCompressor::selectOptimalFormat(const CompressionStats& stats)
		{
			const size_t originalSize = 32 * 32 * 32 * sizeof(VoxelType); // CHUNK_SIZE^3 * 2

			// Check for uniform chunk first
			if (stats.uniformityRatio >= g_compressionConfig.uniformThreshold)
			{
				return CompressionFormat::UNIFORM;
			}

			// Calculate compression ratios for different formats
			std::vector<std::pair<CompressionFormat, float>> ratios;

			if (stats.uniqueVoxelCount <= 16 && stats.estimatedPalette4Bit > 0)
			{
				float ratio = static_cast<float>(stats.estimatedPalette4Bit) / originalSize;
				if (ratio <= g_compressionConfig.maxPaletteSize4Bit)
				{
					ratios.emplace_back(CompressionFormat::PALETTE_4BIT, ratio);
				}
			}

			if (stats.uniqueVoxelCount <= 256 && stats.estimatedPalette8Bit > 0)
			{
				float ratio = static_cast<float>(stats.estimatedPalette8Bit) / originalSize;
				if (ratio <= g_compressionConfig.palette8BitThreshold)
				{
					ratios.emplace_back(CompressionFormat::PALETTE_8BIT, ratio);
				}
			}

			if (stats.estimatedRLE16Bit > 0)
			{
				float ratio = static_cast<float>(stats.estimatedRLE16Bit) / originalSize;
				if (ratio <= g_compressionConfig.rleThreshold)
				{
					ratios.emplace_back(CompressionFormat::RLE_16BIT, ratio);
				}
			}

			if (stats.estimatedRLE32Bit > 0)
			{
				float ratio = static_cast<float>(stats.estimatedRLE32Bit) / originalSize;
				if (ratio <= g_compressionConfig.rleThreshold)
				{
					ratios.emplace_back(CompressionFormat::RLE_32BIT, ratio);
				}
			}

			// Select format with best compression ratio
			if (!ratios.empty())
			{
				auto best = std::min_element(ratios.begin(), ratios.end(),
											 [](const auto& a, const auto& b) { return a.second < b.second; });
				return best->first;
			}

			// If no format provides good compression, use hybrid if enabled
			if (g_compressionConfig.enableHybridCompression)
			{
				return CompressionFormat::HYBRID;
			}

			return CompressionFormat::UNCOMPRESSED;
		}

		// ============================================================================
		// Main Compression Interface
		// ============================================================================

		std::unique_ptr<CompressedData> ChunkCompressor::compressOptimal(
			const VoxelType* voxelData,
			size_t voxelCount)
		{
			CompressionStats stats = analyzeChunk(voxelData, voxelCount);
			CompressionFormat format = selectOptimalFormat(stats);
			return compress(voxelData, voxelCount, format);
		}

		std::unique_ptr<CompressedData> ChunkCompressor::compress(
			const VoxelType* voxelData,
			size_t voxelCount,
			CompressionFormat format)
		{
			if (!voxelData || voxelCount == 0)
				return nullptr;

			switch (format)
			{
				case CompressionFormat::UNIFORM:
					return compressUniform(voxelData, voxelCount, voxelData[0]);

				case CompressionFormat::PALETTE_4BIT:
				{
					auto palette = buildPalette(voxelData, voxelCount, 16);
					return compressPalette4Bit(voxelData, voxelCount, palette);
				}

				case CompressionFormat::PALETTE_8BIT:
				{
					auto palette = buildPalette(voxelData, voxelCount, 256);
					return compressPalette8Bit(voxelData, voxelCount, palette);
				}

				case CompressionFormat::RLE_16BIT:
					return compressRLE16Bit(voxelData, voxelCount);

				case CompressionFormat::RLE_32BIT:
					return compressRLE32Bit(voxelData, voxelCount);

				case CompressionFormat::HYBRID:
					return compressHybrid(voxelData, voxelCount);

				case CompressionFormat::UNCOMPRESSED:
				default:
				{
					auto compressed = std::make_unique<CompressedData>();
					compressed->format = CompressionFormat::UNCOMPRESSED;
					compressed->originalSize = static_cast<uint32_t>(voxelCount * sizeof(VoxelType));
					compressed->compressedSize = compressed->originalSize;
					compressed->data = std::make_unique<uint8_t[]>(compressed->compressedSize);
					std::memcpy(compressed->data.get(), voxelData, compressed->compressedSize);

					if (g_compressionConfig.enableIntegrityChecks)
					{
						compressed->checksum = calculateChecksum(voxelData, compressed->originalSize);
					}

					return compressed;
				}
			}
		}

		// ============================================================================
		// Format-Specific Compression Implementations
		// ============================================================================

		std::unique_ptr<CompressedData> ChunkCompressor::compressUniform(
			const VoxelType* voxelData,
			size_t voxelCount,
			VoxelType uniformValue)
		{
			auto compressed = std::make_unique<CompressedData>();
			compressed->format = CompressionFormat::UNIFORM;
			compressed->originalSize = static_cast<uint32_t>(voxelCount * sizeof(VoxelType));
			compressed->compressedSize = sizeof(VoxelType);
			compressed->data = std::make_unique<uint8_t[]>(compressed->compressedSize);

			// Store only the uniform voxel value
			*reinterpret_cast<VoxelType*>(compressed->data.get()) = uniformValue;

			if (g_compressionConfig.enableIntegrityChecks)
			{
				compressed->checksum = calculateChecksum(&uniformValue, sizeof(VoxelType));
			}

			return compressed;
		}

		std::unique_ptr<CompressedData> ChunkCompressor::compressPalette4Bit(
			const VoxelType* voxelData,
			size_t voxelCount,
			const std::vector<VoxelType>& palette)
		{
			if (palette.size() > 16)
				return nullptr;

			auto compressed = std::make_unique<CompressedData>();
			compressed->format = CompressionFormat::PALETTE_4BIT;
			compressed->originalSize = static_cast<uint32_t>(voxelCount * sizeof(VoxelType));

			// Calculate compressed size: palette count + palette + packed indices
			uint32_t paletteSize = static_cast<uint32_t>(palette.size());
			uint32_t packedIndicesSize = static_cast<uint32_t>((voxelCount + 1) / 2);
			compressed->compressedSize = sizeof(uint32_t) + paletteSize * sizeof(VoxelType) + packedIndicesSize;

			compressed->data = std::make_unique<uint8_t[]>(compressed->compressedSize);
			uint8_t* dataPtr = compressed->data.get();

			// Write palette count
			*reinterpret_cast<uint32_t*>(dataPtr) = paletteSize;
			dataPtr += sizeof(uint32_t);

			// Write palette
			std::memcpy(dataPtr, palette.data(), paletteSize * sizeof(VoxelType));
			dataPtr += paletteSize * sizeof(VoxelType);

			// Convert voxels to palette indices and pack them
			auto indices = convertToPaletteIndices(voxelData, voxelCount, palette);
			pack4BitValues(indices.data(), dataPtr, voxelCount);

			if (g_compressionConfig.enableIntegrityChecks)
			{
				compressed->checksum = calculateChecksum(compressed->data.get(), compressed->compressedSize);
			}

			return compressed;
		}

		std::unique_ptr<CompressedData> ChunkCompressor::compressPalette8Bit(
			const VoxelType* voxelData,
			size_t voxelCount,
			const std::vector<VoxelType>& palette)
		{
			if (palette.size() > 256)
				return nullptr;

			auto compressed = std::make_unique<CompressedData>();
			compressed->format = CompressionFormat::PALETTE_8BIT;
			compressed->originalSize = static_cast<uint32_t>(voxelCount * sizeof(VoxelType));

			// Calculate compressed size: palette count + palette + indices
			uint32_t paletteSize = static_cast<uint32_t>(palette.size());
			compressed->compressedSize = sizeof(uint32_t) + paletteSize * sizeof(VoxelType) + static_cast<uint32_t>(voxelCount);

			compressed->data = std::make_unique<uint8_t[]>(compressed->compressedSize);
			uint8_t* dataPtr = compressed->data.get();

			// Write palette count
			*reinterpret_cast<uint32_t*>(dataPtr) = paletteSize;
			dataPtr += sizeof(uint32_t);

			// Write palette
			std::memcpy(dataPtr, palette.data(), paletteSize * sizeof(VoxelType));
			dataPtr += paletteSize * sizeof(VoxelType);

			// Convert voxels to palette indices
			auto indices = convertToPaletteIndices(voxelData, voxelCount, palette);
			std::memcpy(dataPtr, indices.data(), voxelCount);

			if (g_compressionConfig.enableIntegrityChecks)
			{
				compressed->checksum = calculateChecksum(compressed->data.get(), compressed->compressedSize);
			}

			return compressed;
		}

		std::unique_ptr<CompressedData> ChunkCompressor::compressRLE16Bit(
			const VoxelType* voxelData,
			size_t voxelCount)
		{
			std::vector<RLEEntry16> runs;
			runs.reserve(voxelCount / 4); // Rough estimate

			VoxelType currentVoxel = voxelData[0];
			uint16_t currentRun = 1;

			for (size_t i = 1; i < voxelCount; ++i)
			{
				if (voxelData[i] == currentVoxel && currentRun < UINT16_MAX)
				{
					currentRun++;
				}
				else
				{
					runs.push_back({ currentVoxel, currentRun });
					currentVoxel = voxelData[i];
					currentRun = 1;
				}
			}
			runs.push_back({ currentVoxel, currentRun });

			auto compressed = std::make_unique<CompressedData>();
			compressed->format = CompressionFormat::RLE_16BIT;
			compressed->originalSize = static_cast<uint32_t>(voxelCount * sizeof(VoxelType));
			compressed->compressedSize = sizeof(uint32_t) + static_cast<uint32_t>(runs.size() * sizeof(RLEEntry16));
			compressed->data = std::make_unique<uint8_t[]>(compressed->compressedSize);

			uint8_t* dataPtr = compressed->data.get();

			// Write run count
			*reinterpret_cast<uint32_t*>(dataPtr) = static_cast<uint32_t>(runs.size());
			dataPtr += sizeof(uint32_t);

			// Write runs
			std::memcpy(dataPtr, runs.data(), runs.size() * sizeof(RLEEntry16));

			if (g_compressionConfig.enableIntegrityChecks)
			{
				compressed->checksum = calculateChecksum(compressed->data.get(), compressed->compressedSize);
			}

			return compressed;
		}

		std::unique_ptr<CompressedData> ChunkCompressor::compressRLE32Bit(
			const VoxelType* voxelData,
			size_t voxelCount)
		{
			std::vector<RLEEntry32> runs;
			runs.reserve(voxelCount / 8); // Rough estimate

			VoxelType currentVoxel = voxelData[0];
			uint32_t currentRun = 1;

			for (size_t i = 1; i < voxelCount; ++i)
			{
				if (voxelData[i] == currentVoxel)
				{
					currentRun++;
				}
				else
				{
					runs.push_back({ currentVoxel, currentRun });
					currentVoxel = voxelData[i];
					currentRun = 1;
				}
			}
			runs.push_back({ currentVoxel, currentRun });

			auto compressed = std::make_unique<CompressedData>();
			compressed->format = CompressionFormat::RLE_32BIT;
			compressed->originalSize = static_cast<uint32_t>(voxelCount * sizeof(VoxelType));
			compressed->compressedSize = sizeof(uint32_t) + static_cast<uint32_t>(runs.size() * sizeof(RLEEntry32));
			compressed->data = std::make_unique<uint8_t[]>(compressed->compressedSize);

			uint8_t* dataPtr = compressed->data.get();

			// Write run count
			*reinterpret_cast<uint32_t*>(dataPtr) = static_cast<uint32_t>(runs.size());
			dataPtr += sizeof(uint32_t);

			// Write runs
			std::memcpy(dataPtr, runs.data(), runs.size() * sizeof(RLEEntry32));

			if (g_compressionConfig.enableIntegrityChecks)
			{
				compressed->checksum = calculateChecksum(compressed->data.get(), compressed->compressedSize);
			}

			return compressed;
		}

		std::unique_ptr<CompressedData> ChunkCompressor::compressHybrid(
			const VoxelType* voxelData,
			size_t voxelCount)
		{
			// Try multiple formats and select the best one
			auto uniform = compressUniform(voxelData, voxelCount, voxelData[0]);
			auto palette4 = compressPalette4Bit(voxelData, voxelCount, buildPalette(voxelData, voxelCount, 16));
			auto palette8 = compressPalette8Bit(voxelData, voxelCount, buildPalette(voxelData, voxelCount, 256));
			auto rle16 = compressRLE16Bit(voxelData, voxelCount);

			std::vector<std::unique_ptr<CompressedData>*> candidates = {
				&uniform, &palette4, &palette8, &rle16
			};

			// Find the best compression ratio
			std::unique_ptr<CompressedData>* best = &uniform;
			uint32_t bestSize = uniform->compressedSize;

			for (auto* candidate : candidates)
			{
				if (*candidate && (*candidate)->compressedSize < bestSize)
				{
					best = candidate;
					bestSize = (*candidate)->compressedSize;
				}
			}

			// Return the best result
			auto result = std::move(*best);
			result->format = CompressionFormat::HYBRID;
			return result;
		}

		// ============================================================================
		// Decompression Implementation
		// ============================================================================

		bool ChunkCompressor::decompress(
			const CompressedData& compressed,
			VoxelType* outputBuffer,
			size_t bufferSize)
		{
			if (!outputBuffer || bufferSize == 0 || !compressed.data)
				return false;

			// Verify buffer size
			size_t expectedSize = compressed.originalSize / sizeof(VoxelType);
			if (bufferSize < expectedSize)
				return false;

			// Verify integrity if enabled
			if (g_compressionConfig.enableIntegrityChecks && !verifyIntegrity(compressed))
				return false;

			switch (compressed.format)
			{
				case CompressionFormat::UNCOMPRESSED:
					std::memcpy(outputBuffer, compressed.data.get(), compressed.originalSize);
					return true;

				case CompressionFormat::UNIFORM:
					return decompressUniform(compressed, outputBuffer, bufferSize);

				case CompressionFormat::PALETTE_4BIT:
					return decompressPalette4Bit(compressed, outputBuffer, bufferSize);

				case CompressionFormat::PALETTE_8BIT:
					return decompressPalette8Bit(compressed, outputBuffer, bufferSize);

				case CompressionFormat::RLE_16BIT:
					return decompressRLE16Bit(compressed, outputBuffer, bufferSize);

				case CompressionFormat::RLE_32BIT:
					return decompressRLE32Bit(compressed, outputBuffer, bufferSize);

				case CompressionFormat::HYBRID:
					return decompressHybrid(compressed, outputBuffer, bufferSize);

				default:
					return false;
			}
		}

		// ============================================================================
		// Format-Specific Decompression Implementations
		// ============================================================================

		bool ChunkCompressor::decompressUniform(
			const CompressedData& compressed,
			VoxelType* outputBuffer,
			size_t bufferSize)
		{
			if (compressed.compressedSize < sizeof(VoxelType))
				return false;

			VoxelType uniformValue = *reinterpret_cast<const VoxelType*>(compressed.data.get());
			size_t voxelCount = compressed.originalSize / sizeof(VoxelType);

			for (size_t i = 0; i < voxelCount && i < bufferSize; ++i)
			{
				outputBuffer[i] = uniformValue;
			}

			return true;
		}

		bool ChunkCompressor::decompressPalette4Bit(
			const CompressedData& compressed,
			VoxelType* outputBuffer,
			size_t bufferSize)
		{
			const uint8_t* dataPtr = compressed.data.get();
			const uint8_t* dataEnd = dataPtr + compressed.compressedSize;

			// Read palette count
			if (dataPtr + sizeof(uint32_t) > dataEnd)
				return false;
			uint32_t paletteSize = *reinterpret_cast<const uint32_t*>(dataPtr);
			dataPtr += sizeof(uint32_t);

			if (paletteSize > 16)
				return false;

			// Read palette
			if (dataPtr + paletteSize * sizeof(VoxelType) > dataEnd)
				return false;
			const VoxelType* palette = reinterpret_cast<const VoxelType*>(dataPtr);
			dataPtr += paletteSize * sizeof(VoxelType);

			// Read and unpack indices
			size_t voxelCount = compressed.originalSize / sizeof(VoxelType);
			size_t packedSize = (voxelCount + 1) / 2;

			if (dataPtr + packedSize > dataEnd)
				return false;

			std::vector<uint8_t> indices(voxelCount);
			unpack4BitValues(dataPtr, indices.data(), voxelCount);

			// Convert indices back to voxel values
			for (size_t i = 0; i < voxelCount && i < bufferSize; ++i)
			{
				if (indices[i] < paletteSize)
				{
					outputBuffer[i] = palette[indices[i]];
				}
				else
				{
					outputBuffer[i] = 0; // Error case
				}
			}

			return true;
		}

		bool ChunkCompressor::decompressPalette8Bit(
			const CompressedData& compressed,
			VoxelType* outputBuffer,
			size_t bufferSize)
		{
			const uint8_t* dataPtr = compressed.data.get();
			const uint8_t* dataEnd = dataPtr + compressed.compressedSize;

			// Read palette count
			if (dataPtr + sizeof(uint32_t) > dataEnd)
				return false;
			uint32_t paletteSize = *reinterpret_cast<const uint32_t*>(dataPtr);
			dataPtr += sizeof(uint32_t);

			if (paletteSize > 256)
				return false;

			// Read palette
			if (dataPtr + paletteSize * sizeof(VoxelType) > dataEnd)
				return false;
			const VoxelType* palette = reinterpret_cast<const VoxelType*>(dataPtr);
			dataPtr += paletteSize * sizeof(VoxelType);

			// Read indices
			size_t voxelCount = compressed.originalSize / sizeof(VoxelType);
			if (dataPtr + voxelCount > dataEnd)
				return false;
			const uint8_t* indices = dataPtr;

			// Convert indices back to voxel values
			for (size_t i = 0; i < voxelCount && i < bufferSize; ++i)
			{
				if (indices[i] < paletteSize)
				{
					outputBuffer[i] = palette[indices[i]];
				}
				else
				{
					outputBuffer[i] = 0; // Error case
				}
			}

			return true;
		}

		bool ChunkCompressor::decompressRLE16Bit(
			const CompressedData& compressed,
			VoxelType* outputBuffer,
			size_t bufferSize)
		{
			const uint8_t* dataPtr = compressed.data.get();
			const uint8_t* dataEnd = dataPtr + compressed.compressedSize;

			// Read run count
			if (dataPtr + sizeof(uint32_t) > dataEnd)
				return false;
			uint32_t runCount = *reinterpret_cast<const uint32_t*>(dataPtr);
			dataPtr += sizeof(uint32_t);

			// Read runs
			if (dataPtr + runCount * sizeof(RLEEntry16) > dataEnd)
				return false;
			const RLEEntry16* runs = reinterpret_cast<const RLEEntry16*>(dataPtr);

			// Decompress runs
			size_t outputIndex = 0;
			for (uint32_t i = 0; i < runCount; ++i)
			{
				const RLEEntry16& run = runs[i];
				for (uint16_t j = 0; j < run.runLength && outputIndex < bufferSize; ++j)
				{
					outputBuffer[outputIndex++] = run.voxelType;
				}
			}

			return outputIndex == (compressed.originalSize / sizeof(VoxelType));
		}

		bool ChunkCompressor::decompressRLE32Bit(
			const CompressedData& compressed,
			VoxelType* outputBuffer,
			size_t bufferSize)
		{
			const uint8_t* dataPtr = compressed.data.get();
			const uint8_t* dataEnd = dataPtr + compressed.compressedSize;

			// Read run count
			if (dataPtr + sizeof(uint32_t) > dataEnd)
				return false;
			uint32_t runCount = *reinterpret_cast<const uint32_t*>(dataPtr);
			dataPtr += sizeof(uint32_t);

			// Read runs
			if (dataPtr + runCount * sizeof(RLEEntry32) > dataEnd)
				return false;
			const RLEEntry32* runs = reinterpret_cast<const RLEEntry32*>(dataPtr);

			// Decompress runs
			size_t outputIndex = 0;
			for (uint32_t i = 0; i < runCount; ++i)
			{
				const RLEEntry32& run = runs[i];
				for (uint32_t j = 0; j < run.runLength && outputIndex < bufferSize; ++j)
				{
					outputBuffer[outputIndex++] = run.voxelType;
				}
			}

			return outputIndex == (compressed.originalSize / sizeof(VoxelType));
		}

		bool ChunkCompressor::decompressHybrid(
			const CompressedData& compressed,
			VoxelType* outputBuffer,
			size_t bufferSize)
		{
			// Hybrid format detection would be stored in the data
			// For this implementation, we'll try different formats
			// In practice, we'd store format information in the compressed data

			// Try each format until one succeeds
			if (decompressUniform(compressed, outputBuffer, bufferSize))
				return true;
			if (decompressPalette4Bit(compressed, outputBuffer, bufferSize))
				return true;
			if (decompressPalette8Bit(compressed, outputBuffer, bufferSize))
				return true;
			if (decompressRLE16Bit(compressed, outputBuffer, bufferSize))
				return true;
			if (decompressRLE32Bit(compressed, outputBuffer, bufferSize))
				return true;

			return false;
		}

		// ============================================================================
		// Utility Methods
		// ============================================================================

		float ChunkCompressor::getCompressionRatio(const CompressedData& compressed)
		{
			if (compressed.originalSize == 0)
				return 1.0f;
			return static_cast<float>(compressed.compressedSize) / compressed.originalSize;
		}

		bool ChunkCompressor::verifyIntegrity(const CompressedData& compressed)
		{
			if (!g_compressionConfig.enableIntegrityChecks)
				return true;

			uint32_t calculatedChecksum = calculateChecksum(compressed.data.get(), compressed.compressedSize);
			return calculatedChecksum == compressed.checksum;
		}

		size_t ChunkCompressor::getMemoryUsage(const CompressedData& compressed)
		{
			return sizeof(CompressedData) + compressed.compressedSize;
		}

	} // namespace Core

} // namespace VoxelEngine