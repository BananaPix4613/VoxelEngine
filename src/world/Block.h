#pragma once
#include "../utils/Types.h"

struct BlockData {
    uint32_t topColor;
    uint32_t sideColor;
    uint32_t bottomColor;
    bool isTransparent;
    bool isSolid;
};

class BlockRegistry {
private:
    static BlockData s_blockData[256];

public:
    static void initialize();
    static const BlockData& getData(BlockID id);
    static bool isSolid(BlockID id);
    static bool isTransparent(BlockID id);
};