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

			AtlasUV() : u1(0), v1(0), u2(1), v2(1) {}
			AtlasUV(float u1, float v1, float u2, float v2) : u1(u1), v1(v1), u2(u2), v2(v2) {}

			// Get UV for specific corner (0=TL, 1=TR, 2=BR, 3=BL)
			glm::vec2 getCornerUV(int corner) const;
		};

		class TextureAtlas
		{
		public:
			static constexpr int DEFAULT_ATLAS_SIZE = 16;
			static constexpr int DEFAULT_TEXTURE_SIZE = 16;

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

		private:
			bgfx::TextureHandle m_textureHandle;
			std::unordered_map<std::string, AtlasUV> m_textureMap;
			FileSystem& s_fileSystem;
			int m_atlasSize;
			int m_textureSize;
			bool m_isValid;

			ImageData m_storedImageData;

		public:
			TextureAtlas()
				: m_textureHandle(BGFX_INVALID_HANDLE)
				, m_atlasSize(DEFAULT_ATLAS_SIZE)
				, s_fileSystem(FileSystem::Get())
				, m_textureSize(DEFAULT_TEXTURE_SIZE)
				, m_isValid(false) {}

			~TextureAtlas();

			// Atlas file access methods
			bool loadFromFile(const std::string& atlasPath, const std::string& mappingPath, bool storeImageData = true);
			bool saveToFile(const std::string& atlasPath, const std::string& mappingPath, const ImageData& imageData);

			// Create a simple procedural atlas
			bool createProceduralAtlas();

			// Get texture handle for binding
			bgfx::TextureHandle getTextureHandle() const { return m_textureHandle; }

			// Get UV coordinates for a texture name
			AtlasUV getTextureUV(const std::string& textureName) const;

			// Check if atlas is valid
			bool isValid() const { return m_isValid && bgfx::isValid(m_textureHandle); }

			// Get list of available textures
			std::vector<std::string> getTextureNames() const;

			// Image data access
			const ImageData& getStoredImageData() const { return m_storedImageData; }
			bool hasStoredImageData() const { return m_storedImageData.isValid; }

		private:
			ImageData loadImage(const std::string& path);
			ImageData loadTGA(const std::string& path);
			bool saveTGA(const std::string& path, const ImageData& imageData);

			bool loadMapping(const std::string& path);
			bool saveMapping(const std::string& path);
		};

		// Helper class to manage voxel texture mapping
		class VoxelTextureManager
		{
		private:
			std::unordered_map<VoxelType, std::string> m_voxelTextures;
			std::unique_ptr<TextureAtlas> m_primaryTextureAtlas;
			bool m_isInitialized;

			VoxelTextureManager();

		public:
			~VoxelTextureManager() = default;

			// Singleton access
			static VoxelTextureManager& Get();

			// Initialization methods
			bool Initialize();
			bool InitializeFromFiles(const std::string& atlasPath, const std::string& mappingPath);
			bool InitializeWithProceduralAtlas();
			void Shutdown();

			// Atlas management
			bool LoadAtlas(const std::string& atlasPath, const std::string& mappingPath);
			bool CreateProceduralAtlas();
			bool SaveCurrentAtlas(const std::string& atlasPath, const std::string& mappingPath);
			bool ReloadAtlas();

			// Texture atlas access
			TextureAtlas* getPrimaryTextureAtlas() const { return m_primaryTextureAtlas.get(); }
			bgfx::TextureHandle getTextureHandle() const;
			bool isInitialized() const
			{
				return m_isInitialized && m_primaryTextureAtlas && m_primaryTextureAtlas->isValid();
			}

			// Voxel texture mapping
			std::string getTextureForVoxel(VoxelType voxel) const;
			void setVoxelTexture(VoxelType voxel, const std::string& textureName);
			void removeVoxelTexture(VoxelType voxel);
			bool hasVoxelTexture(VoxelType voxel) const;

			// Atlas texture access
			AtlasUV getTextureUV(const std::string& textureName) const;
			AtlasUV getVoxelUV(VoxelType voxel) const;
			std::vector<std::string> getAvailableTextures() const;

			// Voxel texture management
			std::unordered_map<VoxelType, std::string> getAllVoxelTextures() const { return m_voxelTextures; }
			void setDefaultVoxelTextures();
			void clearVoxelTextures();

			// Validation and diagnostics
			bool validateAllVoxelTextures() const;
			void printAtlasInfo() const;
			void printVoxelTextureMapping() const;

		private:
			void setupDefaultVoxelTextures();
			std::string m_lastAtlasPath;
			std::string m_lastMappingPath;
		};

	} // namespace Rendering

} // namespace VoxelEngine