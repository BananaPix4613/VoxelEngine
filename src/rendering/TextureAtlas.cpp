#pragma once
#include "TextureAtlas.h"

// Development Mode - Enable auto-save
#define VOXEL_AUTO_SAVE_PROCEDURAL_ATLAS

namespace VoxelEngine
{

	namespace Rendering
	{

		using namespace Core;

		glm::vec2 AtlasUV::getCornerUV(int corner) const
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

		TextureAtlas::~TextureAtlas()
		{
			if (bgfx::isValid(m_textureHandle))
			{
				bgfx::destroy(m_textureHandle);
			}
		}

		bool TextureAtlas::loadFromFile(const std::string& atlasPath, const std::string& mappingPath, bool storeImageData)
		{
			// Load the image
			ImageData imageData = loadImage(atlasPath);
			if (!imageData.isValid)
			{
				std::cerr << "Failed to load atlas image: " << atlasPath << std::endl;
				return false;
			}

			// Store image data if requested
			if (storeImageData)
			{
				m_storedImageData = imageData; // Copy the image data
				std::cout << "Stored image data for potential saving (size: " << imageData.data.size() << " bytes)" << std::endl;
			}

			// Create BGFX texture
			const bgfx::Memory* mem = bgfx::alloc((uint32_t)imageData.data.size());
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

		bool TextureAtlas::createProceduralAtlas()
		{
			const int atlasWidth = m_atlasSize * m_textureSize;
			const int atlasHeight = m_atlasSize * m_textureSize;

			ImageData atlasImageData;
			atlasImageData.width = atlasWidth;
			atlasImageData.height = atlasHeight;
			atlasImageData.channels = 4; // RGBA
			atlasImageData.data.resize(atlasWidth * atlasHeight * 4);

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

						atlasImageData.data[pixelIndex + 0] = r;
						atlasImageData.data[pixelIndex + 1] = g;
						atlasImageData.data[pixelIndex + 2] = b;
						atlasImageData.data[pixelIndex + 3] = a;
					}
				}

				// Add to texture map
				float u1 = static_cast<float>(atlasX) / m_atlasSize;
				float v1 = static_cast<float>(atlasY) / m_atlasSize;
				float u2 = static_cast<float>(atlasX + 1) / m_atlasSize;
				float v2 = static_cast<float>(atlasY + 1) / m_atlasSize;

				m_textureMap[textures[i].name] = AtlasUV(u1, v1, u2, v2);
			}

			atlasImageData.isValid = true;

			// Store the image data for potential saving
			m_storedImageData = atlasImageData;

			// Create BGFX texture
			const bgfx::Memory* mem = bgfx::alloc((uint32_t)atlasImageData.data.size());
			memcpy(mem->data, atlasImageData.data.data(), atlasImageData.data.size());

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

			// Auto-save functionality
#ifdef VOXEL_AUTO_SAVE_PROCEDURAL_ATLAS
			if (m_isValid)
			{
				// Create timestamped filenames to avoid overwriting
				auto now = std::chrono::system_clock::now();
				auto time_t = std::chrono::system_clock::to_time_t(now);
				std::tm tm{};
				localtime_s(&tm, &time_t);

				char timestamp[100];
				std::strftime(timestamp, sizeof(timestamp), "%Y%m%d_%H%M%S", &tm);

				std::string atlasPath = "generated_atlas_" + std::string(timestamp) + ".tga";
				std::string mappingPath = "generated_atlas_" + std::string(timestamp) + ".map";

				// Try to create assets directory first
				FileSystem& fs = FileSystem::Get();
				fs.EngineCreateDirectory("assets/generated");

				atlasPath = "assets/generated/" + atlasPath;
				mappingPath = "assets/generated/" + mappingPath;

				if (saveToFile(atlasPath, mappingPath, atlasImageData))
				{
					std::cout << "Auto-saved procedural atlas with timestamp: " << timestamp << std::endl;
				}
				else
				{
					std::cerr << "Failed to auto-save procedural atlas" << std::endl;
				}
			}
#endif

			return m_isValid;
		}

		AtlasUV TextureAtlas::getTextureUV(const std::string& textureName) const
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

		std::vector<std::string> TextureAtlas::getTextureNames() const
		{
			std::vector<std::string> names;
			names.reserve(m_textureMap.size());
			for (const auto& pair : m_textureMap)
			{
				names.push_back(pair.first);
			}
			return names;
		}

		TextureAtlas::ImageData TextureAtlas::loadImage(const std::string& path)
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

		bool TextureAtlas::saveToFile(const std::string& atlasPath, const std::string& mappingPath, const ImageData& imageData)
		{
			if (!imageData.isValid)
			{
				std::cerr << "Invalid image data provided to saveToFile" << std::endl;
				return false;
			}

			// Save the atlas image as TGA
			if (!saveTGA(atlasPath, imageData))
			{
				std::cerr << "Failed to save atlas image: " << atlasPath << std::endl;
				return false;
			}

			// Save the mapping file
			if (!saveMapping(mappingPath))
			{
				std::cerr << "Failed to save mapping file: " << mappingPath << std::endl;
				return false;
			}

			std::cout << "Successfully saved texture atlas:" << std::endl;
			std::cout << "  Image: " << atlasPath << std::endl;
			std::cout << "  Mapping: " << mappingPath << std::endl;
			return true;
		}

		TextureAtlas::ImageData TextureAtlas::loadTGA(const std::string& path)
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

		bool TextureAtlas::saveTGA(const std::string& path, const ImageData& imageData)
		{
			if (!imageData.isValid)
			{
				std::cerr << "Invalid image data provided to saveTGA: " << path << std::endl;
				return false;
			}

			FilePtr file = s_fileSystem.OpenFile(path, FileMode::Write);
			if (!file)
			{
				std::cerr << "Cannot create TGA file: " << path << std::endl;
				return false;
			}

			// Create TGA header for uncompressed true-color image
			uint8_t header[18] = { 0 };
			header[2] = 2;                               // Image type: uncompressed true-color
			header[12] = imageData.width & 0xFF;         // Width low byte
			header[13] = (imageData.width >> 8) & 0xFF;  // Width high byte
			header[14] = imageData.height & 0xFF;        // Height low byte
			header[15] = (imageData.height >> 8) & 0xFF; // Height high byte
			header[16] = 32;                             // Bits per pixel (RGBA)
			header[17] = 0x20;                           // Image descriptor (top-left origin)

			// Write header
			if (file->Write(header, 18) != 18)
			{
				std::cerr << "Failed to write TGA header: " << path << std::endl;
				return false;
			}

			// Convert RGBA to BGRA for TGA format
			std::vector<uint8_t> tgaData(imageData.data.size());
			for (size_t i = 0; i < imageData.data.size(); i += 4)
			{
				tgaData[i + 0] = imageData.data[i + 2]; // B
				tgaData[i + 1] = imageData.data[i + 1]; // G
				tgaData[i + 2] = imageData.data[i + 0]; // R
				tgaData[i + 3] = imageData.data[i + 3]; // A
			}

			// Write image data
			if (file->Write(tgaData.data(), tgaData.size()) != tgaData.size())
			{
				std::cerr << "Failed to write TGA image data: " << path << std::endl;
				return false;
			}

			file->Flush();
			std::cout << "Successfully saved TGA file: " << path << std::endl;
			return true;
		}

		bool TextureAtlas::loadMapping(const std::string& path)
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

		bool TextureAtlas::saveMapping(const std::string& path)
		{
			FilePtr file = s_fileSystem.OpenFile(path, FileMode::Write);
			if (!file)
			{
				std::cerr << "Cannot create mapping file: " << path << std::endl;
				return false;
			}

			// Write header information
			std::string content = "# Texture Atlas Mapping File\n";
			content += "# Generated by VoxelEngine TextureAtlas\n\n";
			content += "atlas_size " + std::to_string(m_atlasSize) + "\n";
			content += "texture_size " + std::to_string(m_textureSize) + "\n\n";
			content += "# Texture mappings: name atlas_x atlas_y\n";

			// Write texture mappings
			for (const auto& pair : m_textureMap)
			{
				const std::string& name = pair.first;
				const AtlasUV& uv = pair.second;

				// Convert UV coordinates back to atlas coordinates
				int atlasX = static_cast<int>(uv.u1 * m_atlasSize);
				int atlasY = static_cast<int>(uv.v1 * m_atlasSize);

				content += name + " " + std::to_string(atlasX) + " " + std::to_string(atlasY) + "\n";
			}

			file->WriteText(content);
			file->Flush();
			std::cout << "Successfully saved mapping file: " << path << std::endl;
			return true;
		}

		VoxelTextureManager::VoxelTextureManager()
			: m_isInitialized(false)
		{
			m_primaryTextureAtlas = std::make_unique<TextureAtlas>();
		}

		VoxelTextureManager& VoxelTextureManager::Get()
		{
			static VoxelTextureManager instance;
			return instance;
		}

		bool VoxelTextureManager::Initialize()
		{
			if (m_isInitialized)
			{
				std::cout << "VoxelTextureManager already initialized" << std::endl;
				return true;
			}

			// Try to load from default files first, fallback to procedural
			std::string defaultAtlasPath = "assets/textures/atlas.tga";
			std::string defaultMappingPath = "assets/textures/atlas.map";

			if (InitializeFromFiles(defaultAtlasPath, defaultMappingPath))
			{
				std::cout << "VoxelTextureManager initialized from files" << std::endl;
				return true;
			}

			std::cout << "Failed to load default atlas files, creating procedural atlas" << std::endl;
			return InitializeWithProceduralAtlas();
		}

		bool VoxelTextureManager::InitializeFromFiles(const std::string& atlasPath, const std::string& mappingPath)
		{
			if (!m_primaryTextureAtlas)
			{
				m_primaryTextureAtlas = std::make_unique<TextureAtlas>();
			}

			// Load with image data storage enabled by default
			if (m_primaryTextureAtlas->loadFromFile(atlasPath, mappingPath, true))
			{
				m_lastAtlasPath = atlasPath;
				m_lastMappingPath = mappingPath;
				setupDefaultVoxelTextures();
				m_isInitialized = true;
				return true;
			}

			return false;
		}

		bool VoxelTextureManager::InitializeWithProceduralAtlas()
		{
			if (!m_primaryTextureAtlas)
			{
				m_primaryTextureAtlas = std::make_unique<TextureAtlas>();
			}

			if (m_primaryTextureAtlas->createProceduralAtlas())
			{
				setupDefaultVoxelTextures();
				m_isInitialized = true;
				return true;
			}

			return false;
		}

		void VoxelTextureManager::Shutdown()
		{
			m_voxelTextures.clear();
			m_primaryTextureAtlas.reset();
			m_isInitialized = false;
			m_lastAtlasPath.clear();
			m_lastMappingPath.clear();
		}

		bool VoxelTextureManager::LoadAtlas(const std::string& atlasPath, const std::string& mappingPath)
		{
			if (!m_primaryTextureAtlas)
			{
				m_primaryTextureAtlas = std::make_unique<TextureAtlas>();
			}

			if (m_primaryTextureAtlas->loadFromFile(atlasPath, mappingPath))
			{
				m_lastAtlasPath = atlasPath;
				m_lastMappingPath = mappingPath;
				m_isInitialized = true;
				return true;
			}

			return false;
		}

		bool VoxelTextureManager::CreateProceduralAtlas()
		{
			if (!m_primaryTextureAtlas)
			{
				m_primaryTextureAtlas = std::make_unique<TextureAtlas>();
			}

			bool success = m_primaryTextureAtlas->createProceduralAtlas();
			if (success)
			{
				m_isInitialized = true;
			}
			return success;
		}

		bool VoxelTextureManager::SaveCurrentAtlas(const std::string& atlasPath, const std::string& mappingPath)
		{
			if (!isInitialized())
			{
				std::cerr << "Cannot save atlas: VoxelTextureManager not initialized" << std::endl;
				return false;
			}

			// Check if we have stored image data to work with
			if (!m_primaryTextureAtlas->hasStoredImageData())
			{
				std::cerr << "Cannot save atlas: No image data stored. Atlas may have been loaded from external source without retaining pixel data." << std::endl;
				std::cerr << "Consider regenerating the atlas with CreateProceduralAtlas() or loading with data retention enabled." << std::endl;
				return false;
			}

			const TextureAtlas::ImageData& imageData = m_primaryTextureAtlas->getStoredImageData();

			if (!m_primaryTextureAtlas->saveToFile(atlasPath, mappingPath, imageData))
			{
				std::cerr << "Failed to save atlas files" << std::endl;
				return false;
			}

			// Update stored paths for reload functionality
			m_lastAtlasPath = atlasPath;
			m_lastMappingPath = mappingPath;

			std::cout << "Successfully saved current atlas to:" << std::endl;
			std::cout << "  Image: " << atlasPath << std::endl;
			std::cout << "  Mapping: " << mappingPath << std::endl;

			return false;
		}

		bool VoxelTextureManager::ReloadAtlas()
		{
			if (m_lastAtlasPath.empty() || m_lastMappingPath.empty())
			{
				std::cerr << "Cannot reload atlas: no previous paths stored" << std::endl;
				return false;
			}

			return LoadAtlas(m_lastAtlasPath, m_lastMappingPath);
		}

		bgfx::TextureHandle VoxelTextureManager::getTextureHandle() const
		{
			if (isInitialized())
			{
				return m_primaryTextureAtlas->getTextureHandle();
			}
			return BGFX_INVALID_HANDLE;
		}

		std::string VoxelTextureManager::getTextureForVoxel(VoxelType voxel) const
		{
			auto it = m_voxelTextures.find(voxel);
			return (it != m_voxelTextures.end()) ? it->second : "stone"; // Default fallback
		}

		void VoxelTextureManager::setVoxelTexture(VoxelType voxel, const std::string& textureName)
		{
			// Validate that the texture exists in the atlas
			if (isInitialized())
			{
				AtlasUV uv = m_primaryTextureAtlas->getTextureUV(textureName);
				// If texture doesn't exist, getTextureUV will log a warning
			}

			m_voxelTextures[voxel] = textureName;
		}

		void VoxelTextureManager::removeVoxelTexture(VoxelType voxel)
		{
			m_voxelTextures.erase(voxel);
		}

		bool VoxelTextureManager::hasVoxelTexture(VoxelType voxel) const
		{
			return m_voxelTextures.find(voxel) != m_voxelTextures.end();
		}

		AtlasUV VoxelTextureManager::getTextureUV(const std::string& textureName) const
		{
			if (isInitialized())
			{
				return m_primaryTextureAtlas->getTextureUV(textureName);
			}
			return AtlasUV(); // Default UV
		}

		AtlasUV VoxelTextureManager::getVoxelUV(VoxelType voxel) const
		{
			std::string textureName = getTextureForVoxel(voxel);
			return getTextureUV(textureName);
		}

		std::vector<std::string> VoxelTextureManager::getAvailableTextures() const
		{
			if (isInitialized())
			{
				return m_primaryTextureAtlas->getTextureNames();
			}
			return {};
		}

		void VoxelTextureManager::setDefaultVoxelTextures()
		{
			setupDefaultVoxelTextures();
		}

		void VoxelTextureManager::clearVoxelTextures()
		{
			m_voxelTextures.clear();
		}

		bool VoxelTextureManager::validateAllVoxelTextures() const
		{
			if (!isInitialized())
			{
				std::cerr << "Cannot validate textures: VoxelTextureManager not initialized" << std::endl;
				return false;
			}

			std::vector<std::string> availableTextures = getAvailableTextures();
			bool allValid = true;

			for (const auto& pair : m_voxelTextures)
			{
				const std::string& textureName = pair.second;
				bool found = std::find(availableTextures.begin(), availableTextures.end(), textureName) != availableTextures.end();

				if (!found)
				{
					std::cerr << "Warning: Voxel type " << static_cast<int>(pair.first)
						<< " references missing texture: " << textureName << std::endl;
					allValid = false;
				}
			}

			if (allValid)
			{
				std::cout << "All voxel texture references are valid" << std::endl;
			}
			
			return allValid;
		}

		void VoxelTextureManager::printAtlasInfo() const
		{
			if (!isInitialized())
			{
				std::cout << "VoxelTextureManager not initialized" << std::endl;
				return;
			}

			std::vector<std::string> textures = getAvailableTextures();
			std::cout << "=== Texture Atlas Information ===" << std::endl;
			std::cout << "Status: " << (isInitialized() ? "Initialized" : "Not Initialized") << std::endl;
			std::cout << "Available Textures: " << textures.size() << std::endl;

			for (const auto& texture : textures)
			{
				AtlasUV uv = getTextureUV(texture);
				std::cout << "  " << texture << " -> UV(" << uv.u1 << ", " << uv.v1 << ", " << uv.u2 << ", " << uv.v2 << ")" << std::endl;
			}
		}

		void VoxelTextureManager::printVoxelTextureMapping() const
		{
			std::cout << "=== Voxel Texture Mapping ===" << std::endl;
			std::cout << "Mapped Voxels: " << m_voxelTextures.size() << std::endl;

			for (const auto& pair : m_voxelTextures)
			{
				std::cout << "  Voxel " << static_cast<int>(pair.first) << " -> " << pair.second << std::endl;
			}
		}

		void VoxelTextureManager::setupDefaultVoxelTextures()
		{
			// Clear existing mappings
			m_voxelTextures.clear();

			// Set up default mappings based on available textures
			std::vector<std::string> availableTextures;
			if (isInitialized())
			{
				availableTextures = getAvailableTextures();
			}

			// Helper lambda to set texture if available
			auto setIfAvailable = [&](VoxelType voxel, const std::string& textureName)
				{
					if (std::find(availableTextures.begin(), availableTextures.end(), textureName) != availableTextures.end())
					{
						m_voxelTextures[voxel] = textureName;
					}
				};

			// Default mappings - these match the procedural atlas textures
			setIfAvailable(VoxelTypes::STONE, "stone");
			setIfAvailable(VoxelTypes::DIRT, "dirt");
			setIfAvailable(VoxelTypes::GRASS, "grass_top");
			setIfAvailable(VoxelTypes::WATER, "water");

			// Additional mappings if textures are available
			setIfAvailable(static_cast<VoxelType>(4), "wood");      // Assuming wood voxel type
			setIfAvailable(static_cast<VoxelType>(5), "leaves");    // Assuming leaves voxel type  
			setIfAvailable(static_cast<VoxelType>(6), "sand");      // Assuming sand voxel type
			setIfAvailable(static_cast<VoxelType>(7), "cobble");    // Assuming cobble voxel type
			setIfAvailable(static_cast<VoxelType>(8), "brick");     // Assuming brick voxel type

			std::cout << "Set up " << m_voxelTextures.size() << " default voxel texture mappings" << std::endl;
		}

	} // namespace Rendering

} // namespace VoxelEngine