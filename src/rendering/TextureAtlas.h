#pragma once
#include "platform/FileSystem.h"
#include "VoxelStorage.h"
#include <unordered_map>
#include <string>
#include <bgfx/bgfx.h>
#include <iostream>

namespace VoxelEngine
{

	namespace Rendering
	{

		using namespace Core;

		// UV coordinates for a texture in the atlas
		struct AtlasUV
		{
			float u1, v1; // Top-left
			float u2, v2; // Bottom-right

			AtlasUV() : u1(0), v1(0), u2(1), v2(1)
			{
			}
			AtlasUV(float u1, float v1, float u2, float v2) : u1(u1), v1(v1), u2(u2), v2(v2)
			{
			}

			// Get UV for specific corner (0=TL, 1=TR, 2=BR, 3=BL)
			glm::vec2 getCornerUV(int corner) const
			{
				switch (corner)
				{
					case 0: return { u1, v1 }; // Top-left
					case 1: return { u2, v1 }; // Top-right
					case 2: return { u2, v2 }; // Bottom-right
					case 3: return { u1, v2 }; // Bottom-left
					default: return { u1, v1 };
				}
			}
		};

		class TextureAtlas
		{
		public:
			static constexpr int DEFAULT_ATLAS_SIZE = 16;
			static constexpr int DEFAULT_TEXTURE_SIZE = 16;

		private:
			bgfx::TextureHandle m_textureHandle;
			std::unordered_map<std::string, AtlasUV> m_textureMap;
			FileSystem& s_fileSystem;
			int m_atlasSize;
			int m_textureSize;
			bool m_isValid;

			// Image loading helper
			struct ImageData
			{
				std::vector<uint8_t> data;
				int width, height, channels;
				bool isValid;

				ImageData() : width(0), height(0), channels(0), isValid(false)
				{
				}
			};

		public:
			TextureAtlas()
				: m_textureHandle(BGFX_INVALID_HANDLE)
				, m_atlasSize(DEFAULT_ATLAS_SIZE)
				, s_fileSystem(FileSystem::Get())
				, m_textureSize(DEFAULT_TEXTURE_SIZE)
				, m_isValid(false)
			{
			}

			~TextureAtlas()
			{
				if (bgfx::isValid(m_textureHandle))
				{
					bgfx::destroy(m_textureHandle);
				}
			}

			// Load atlas from file
			bool loadFromFile(const std::string& atlasPath, const std::string& mappingPath)
			{
				// Load the image
				ImageData imageData = loadImage(atlasPath);
				if (!imageData.isValid)
				{
					std::cerr << "Failed to load atlas image: " << atlasPath << std::endl;
					return false;
				}

				// Create BGFX texture
				const bgfx::Memory* mem = bgfx::alloc(imageData.data.size());
				if (!mem)
				{
					std::cerr << "Failed to allocate texture memory" << std::endl;
					return false;
				}

				memcpy(mem->data, imageData.data.data(), imageData.data.size());

				m_textureHandle = bgfx::createTexture2D(
					static_cast<uint16_t>(imageData.width),
					static_cast<uint16_t>(imageData.height),
					false, // No mipmaps for now
					1,     // Number of layers
					bgfx::TextureFormat::RGBA8,
					BGFX_TEXTURE_NONE,
					mem
				);

				if (!bgfx::isValid(m_textureHandle))
				{
					std::cerr << "Failed to create BGFX texture" << std::endl;
					return false;
				}

				// Load the mapping file
				if (!loadMapping(mappingPath))
				{
					std::cerr << "Failed to load atlas mapping: " << mappingPath << std::endl;
					bgfx::destroy(m_textureHandle);
					m_textureHandle = BGFX_INVALID_HANDLE;
					return false;
				}

				m_isValid = true;
				std::cout << "Successfully loaded texture atlas: " << atlasPath << std::endl;
				std::cout << "  Size: " << imageData.width << "x" << imageData.height << std::endl;
				std::cout << "  Textures: " << m_textureMap.size() << std::endl;

				return true;
			}

			// Create a simple procedural atlas
			bool createProceduralAtlas()
			{
				const int atlasWidth = m_atlasSize * m_textureSize;
				const int atlasHeight = m_atlasSize * m_textureSize;

				std::vector<uint8_t> atlasData(atlasWidth * atlasHeight * 4);

				// Define some basic textures
				struct TextureInfo
				{
					std::string name;
					uint32_t color;
				};

				std::vector<TextureInfo> textures = {
					{"dirt",      0xFF8B4513},
					{"stone",     0xFF808080},
					{"grass_top", 0xFF228B22},
					{"grass_side",0xFF9ACD32},
					{"wood",      0xFFDEB887},
					{"leaves",    0xFF32CD32},
					{"sand",      0xFFF4A460},
					{"water",     0xFF4169E1},
					{"cobble",    0xFF696969},
					{"brick",     0xFFB22222}
				};

				// Generate atlas
				for (int i = 0; i < std::min(static_cast<int>(textures.size()), m_atlasSize * m_atlasSize); ++i)
				{
					int atlasX = i % m_atlasSize;
					int atlasY = i / m_atlasSize;

					uint32_t color = textures[i].color;
					uint8_t r = (color >> 16) & 0xFF;
					uint8_t g = (color >> 8) & 0xFF;
					uint8_t b = color & 0xFF;
					uint8_t a = 255;

					// Fill texture rectangle
					for (int y = 0; y < m_textureSize; ++y)
					{
						for (int x = 0; x < m_textureSize; ++x)
						{
							int pixelX = atlasX * m_textureSize + x;
							int pixelY = atlasY * m_textureSize + y;
							int pixelIndex = (pixelY * atlasWidth + pixelX) * 4;

							atlasData[pixelIndex + 0] = r;
							atlasData[pixelIndex + 1] = g;
							atlasData[pixelIndex + 2] = b;
							atlasData[pixelIndex + 3] = a;
						}
					}

					// Add to texture map
					float u1 = static_cast<float>(atlasX) / m_atlasSize;
					float v1 = static_cast<float>(atlasY) / m_atlasSize;
					float u2 = static_cast<float>(atlasX + 1) / m_atlasSize;
					float v2 = static_cast<float>(atlasY + 1) / m_atlasSize;

					m_textureMap[textures[i].name] = AtlasUV(u1, v1, u2, v2);
				}

				// Create BGFX texture
				const bgfx::Memory* mem = bgfx::alloc(atlasData.size());
				memcpy(mem->data, atlasData.data(), atlasData.size());

				m_textureHandle = bgfx::createTexture2D(
					static_cast<uint16_t>(atlasWidth),
					static_cast<uint16_t>(atlasHeight),
					false,
					1,
					bgfx::TextureFormat::RGBA8,
					BGFX_TEXTURE_NONE,
					mem
				);

				m_isValid = bgfx::isValid(m_textureHandle);
				return m_isValid;
			}

			// Get texture handle for binding
			bgfx::TextureHandle getTextureHandle() const
			{
				return m_textureHandle;
			}

			// Get UV coordinates for a texture name
			AtlasUV getTextureUV(const std::string& textureName) const
			{
				auto it = m_textureMap.find(textureName);
				if (it != m_textureMap.end())
				{
					return it->second;
				}

				// Return default UV (full texture) if not found
				std::cerr << "Warning: Texture '" << textureName << "' not found in atlas" << std::endl;
				return AtlasUV();
			}

			// Check if atlas is valid
			bool isValid() const
			{
				return m_isValid && bgfx::isValid(m_textureHandle);
			}

			// Get list of available textures
			std::vector<std::string> getTextureNames() const
			{
				std::vector<std::string> names;
				names.reserve(m_textureMap.size());
				for (const auto& pair : m_textureMap)
				{
					names.push_back(pair.first);
				}
				return names;
			}

		private:
			ImageData loadImage(const std::string& path)
			{
				ImageData result;

				if (!s_fileSystem.FileExists(path))
				{
					std::cerr << "Image path does not exist" << std::endl;
					return result;
				}

				// Check if it's a TGA file (simple format)
				if (s_fileSystem.GetExtension(path) == ".tga" ||
					s_fileSystem.GetExtension(path) == ".TGA")
				{
					result = loadTGA(path);
				}
				else
				{
					std::cerr << "Unsupported image format: " << path << std::endl;
					std::cerr << "Currently only TGA format is supported" << std::endl;
				}

				return result;
			}

			ImageData loadTGA(const std::string& path)
			{
				ImageData result;

				FilePtr file = s_fileSystem.OpenFile(path, FileMode::Read);
				if (!file)
				{
					std::cerr << "Cannot open TGA file: " << path << std::endl;
					return result;
				}

				if (file->GetSize() < 18)
				{
					std::cerr << "Invalid TGA header in: " << path << std::endl;
					return result;
				}

				// Read TGA header
				uint8_t header[18];
				file->Read(reinterpret_cast<char*>(header), 18);

				// Check if it's an uncompressed true-color image
				if (header[2] != 2)
				{
					std::cerr << "Only uncompressed TGA images are supported: " << path << std::endl;
					return result;
				}

				result.width = header[12] | (header[13] << 8);
				result.height = header[14] | (header[15] << 8);
				int bitsPerPixel = header[16];

				if (bitsPerPixel != 24 && bitsPerPixel != 32)
				{
					std::cerr << "Only 24-bit and 32-bit TGA images are supported: " << path << std::endl;
					return result;
				}

				result.channels = bitsPerPixel / 8;
				int imageSize = result.width * result.height * result.channels;

				std::vector<uint8_t> tgaData(imageSize);
				file->Read(reinterpret_cast<char*>(tgaData.data()), imageSize);

				// Convert BGR(A) to RGBA
				result.data.resize(result.width * result.height * 4);
				for (int i = 0; i < result.width * result.height; ++i)
				{
					if (result.channels == 3)
					{
						result.data[i * 4 + 0] = tgaData[i * 3 + 2]; // R
						result.data[i * 4 + 1] = tgaData[i * 3 + 1]; // G
						result.data[i * 4 + 2] = tgaData[i * 3 + 0]; // B
						result.data[i * 4 + 3] = 255;
					}
					else
					{
						result.data[i * 4 + 0] = tgaData[i * 4 + 2]; // R
						result.data[i * 4 + 1] = tgaData[i * 4 + 1]; // G
						result.data[i * 4 + 2] = tgaData[i * 4 + 0]; // B
						result.data[i * 4 + 3] = tgaData[i * 4 + 3]; // A
					}
				}

				result.isValid = true;
				return result;
			}

			bool loadMapping(const std::string& path)
			{
				FilePtr file = s_fileSystem.OpenFile(path, FileMode::Read);
				if (!file)
				{
					std::cerr << "Cannot open mapping file: " << path << std::endl;
					return false;
				}

				std::string line;
				while (file->ReadLine(line))
				{
					// Skip comments and empty lines
					if (line.empty() || line[0] == '#') continue;

					std::istringstream iss(line);
					std::string command;
					iss >> command;

					if (command == "atlas_size")
					{
						iss >> m_atlasSize;
					}
					else if (command == "texture_size")
					{
						iss >> m_textureSize;
					}
					else
					{
						// Texture entry: name atlas_x atlas_y
						std::string name = command;
						int atlasX, atlasY;
						if (iss >> atlasX >> atlasY)
						{
							float u1 = static_cast<float>(atlasX) / m_atlasSize;
							float v1 = static_cast<float>(atlasY) / m_atlasSize;
							float u2 = static_cast<float>(atlasX + 1) / m_atlasSize;
							float v2 = static_cast<float>(atlasY + 1) / m_atlasSize;

							m_textureMap[name] = AtlasUV(u1, v1, u2, v2);
						}
					}
				}

				return !m_textureMap.empty();
			}
		};

		// Helper class to manage voxel texture mapping
		class VoxelTextureManager
		{
		private:
			std::unordered_map<VoxelType, std::string> m_voxelTextures;
			const TextureAtlas* m_primaryTextureAtlas;

		public:
			VoxelTextureManager()
			{
				// Default mappings
				m_voxelTextures[VoxelTypes::STONE] = "stone";
				m_voxelTextures[VoxelTypes::DIRT] = "dirt";
				m_voxelTextures[VoxelTypes::GRASS] = "grass-top";
				m_voxelTextures[VoxelTypes::WATER] = "water";
				// Add more mappings as needed
			}

			static VoxelTextureManager& Get()
			{
				static VoxelTextureManager instance;
				return instance;
			}

			const TextureAtlas* getPrimaryTextureAtlas() const
			{
				return m_primaryTextureAtlas;
			}

			std::string getTextureForVoxel(VoxelType voxel) const
			{
				auto it = m_voxelTextures.find(voxel);
				return (it != m_voxelTextures.end()) ? it->second : "stone"; // Default fallback
			}

			void setVoxelTexture(VoxelType voxel, const std::string& textureName)
			{
				m_voxelTextures[voxel] = textureName;
			}
		};

	} // namespace Rendering

} // namespace VoxelEngine