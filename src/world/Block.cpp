#include "Block.h"

BlockData BlockRegistry::s_blockData[256];

void BlockRegistry::initialize() {
    // Initialize all blocks to air by default
    for (int i = 0; i < 256; ++i) {
        s_blockData[i] = {
            0x00000000, // transparent
            0x00000000,
            0x00000000,
            true,       // transparent
            false       // not solid
        };
    }

    // Define block types
    // BGFX uses ABGR format (0xAABBGGRR in memory)
    // So for a color like RGB(255, 0, 0) red, we need 0xFF0000FF

    // Stone - gray (RGB: 119, 119, 119)
    s_blockData[(int)BlockType::Stone] = {
        0xFF777777, // top: gray
        0xFF666666, // side: slightly darker gray
        0xFF555555, // bottom: darker gray
        false,      // not transparent
        true        // solid
    };

    // Dirt - brown (RGB: 61, 40, 23 -> BGR: 23, 40, 61)
    s_blockData[(int)BlockType::Dirt] = {
        0xFF17283D, // top: brown
        0xFF17283D, // side: brown
        0xFF0F1A2B, // bottom: darker brown
        false,
        true
    };

    // Grass - green top, dirt sides
    s_blockData[(int)BlockType::Grass] = {
        0xFF3A9D3A, // top: green (RGB: 58, 157, 58)
        0xFF2B7328, // side: darker green with brown tint
        0xFF17283D, // bottom: dirt brown
        false,
        true
    };

    // Sand - sand color (RGB: 221, 221, 160 -> BGR: 160, 221, 221)
    s_blockData[(int)BlockType::Sand] = {
        0xFFA0DDDD, // top: sand color (BGR format)
        0xFF90CCCC, // side: slightly darker sand
        0xFF80BBBB, // bottom: darker sand
        false,
        true
    };

    // Water - semi-transparent blue (RGB: 51, 51, 255 -> BGR: 255, 51, 51)
    // The alpha value 0x88 gives it transparency
    s_blockData[(int)BlockType::Water] = {
        0xFFFF3333, // top: semi-transparent blue (BGR format)
        0xFFFF2222, // side: slightly darker blue
        0xFFFF1111, // bottom: darkest blue
        true,       // transparent
        false       // not solid (can walk through)
    };
}

const BlockData& BlockRegistry::getData(BlockID id) {
    return s_blockData[id];
}

bool BlockRegistry::isSolid(BlockID id) {
    return s_blockData[id].isSolid;
}

bool BlockRegistry::isTransparent(BlockID id) {
    return s_blockData[id].isTransparent;
}