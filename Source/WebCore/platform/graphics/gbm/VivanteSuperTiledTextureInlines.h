/*
 * Copyright (C) 2025 Igalia S.L.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 *
 * THIS SOFTWARE IS PROVIDED BY APPLE INC. AND ITS CONTRIBUTORS ``AS IS''
 * AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO,
 * THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
 * PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL APPLE INC. OR ITS CONTRIBUTORS
 * BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
 * CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
 * SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
 * INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
 * CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
 * ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF
 * THE POSSIBILITY OF SUCH DAMAGE.
 */

#pragma once

#if USE(GBM)
#if PLATFORM(WPE)

#include "VivanteSuperTiledTexture.h"
#include <cstring>
#include <wtf/StdLibExtras.h>

namespace WebCore {

ALWAYS_INLINE VivanteSuperTiledTexture::VivanteSuperTiledTexture(void* texels, unsigned stride)
    : m_texels(static_cast<uint32_t*>(texels))
    , m_stride(stride)
    , m_superTilesInStride(stride / sizeof(uint32_t) / SuperTileWidth)
{
    // Stride must be super-tile aligned.
    ASSERT(!(stride % (SuperTileWidth * sizeof(uint32_t))));
}

ALWAYS_INLINE unsigned VivanteSuperTiledTexture::getSuperTileIndex(unsigned x, unsigned y) const
{
    unsigned ySuperTile = y / SuperTileWidth;
    unsigned xSuperTile = x / SuperTileWidth;
    return ySuperTile * m_superTilesInStride + xSuperTile;
}

WTF_ALLOW_UNSAFE_BUFFER_USAGE_BEGIN

ALWAYS_INLINE uint32_t* VivanteSuperTiledTexture::getTexel(unsigned x, unsigned y) const
{
    // Compiler will optimize power-of-two modulo/division.
    unsigned skipSuperTiles = getSuperTileIndex(x, y);

    unsigned xTexelInSuperTile = x % SuperTileWidth;
    unsigned yTexelInSuperTile = y % SuperTileWidth;
    unsigned texelIndexInSuperTile = zCurveTexelLUT()[yTexelInSuperTile][xTexelInSuperTile];

    return m_texels + skipSuperTiles * SuperTileTexels + texelIndexInSuperTile;
}

ALWAYS_INLINE void VivanteSuperTiledTexture::writeTexel(unsigned x, unsigned y, uint32_t color)
{
    *getTexel(x, y) = color;
}

// This implementation iterates over super-tiles first, then tiles within each super-tile,
// avoiding repeated x-axis super-tile resolution for each tile.
template<typename WriteFunction>
ALWAYS_INLINE void VivanteSuperTiledTexture::writeLineInternal(unsigned x, unsigned y, unsigned width, const uint32_t* colors, WriteFunction&& writeFunction)
{
    unsigned skipSuperTiles = getSuperTileIndex(x, y);

    uint32_t* texelsWithOffset = m_texels + skipSuperTiles * SuperTileTexels;

    unsigned xTexelInSuperTile = x % SuperTileWidth;
    unsigned yTexelInSuperTile = y % SuperTileWidth;

    const auto& zCurveTexelLUTY = zCurveTexelLUT()[yTexelInSuperTile];

    unsigned texelsConsumed;

    auto writeTexels = [&zCurveTexelLUTY, &writeFunction, &texelsWithOffset, colors](unsigned xTexelInSuperTile, unsigned sourceOffset, unsigned writeWidth) ALWAYS_INLINE_LAMBDA {
        unsigned texelIndexInSuperTile = zCurveTexelLUTY[xTexelInSuperTile];
        writeFunction(texelsWithOffset + texelIndexInSuperTile, colors, sourceOffset, writeWidth);
    };

    if (xTexelInSuperTile > 0) {
        unsigned widthInSuperTile = SuperTileWidth - xTexelInSuperTile;
        texelsConsumed = widthInSuperTile % TileWidth;
        if (texelsConsumed > 0) {
            if (width > texelsConsumed)
                writeTexels(xTexelInSuperTile, 0, texelsConsumed);
            else {
                writeTexels(xTexelInSuperTile, 0, width);
                return;
            }
        }

        auto writeFirstSuperTileFullTiles = [xTexelInSuperTile, &texelsConsumed, &writeTexels](unsigned widthToWrite) ALWAYS_INLINE_LAMBDA {
            unsigned fullTilesInSuperTileWidth = widthToWrite / TileWidth * TileWidth;
            do {
                writeTexels(xTexelInSuperTile + texelsConsumed, texelsConsumed, TileWidth);
                texelsConsumed += TileWidth;
            } while (texelsConsumed < fullTilesInSuperTileWidth);
        };

        if (width > widthInSuperTile) {
            if (widthInSuperTile >= TileWidth)
                writeFirstSuperTileFullTiles(widthInSuperTile);

            texelsWithOffset += SuperTileTexels;
        } else {
            widthInSuperTile = width - texelsConsumed;
            if (widthInSuperTile > TileWidth) {
                writeFirstSuperTileFullTiles(widthInSuperTile);

                if (width > texelsConsumed)
                    writeTexels(xTexelInSuperTile + texelsConsumed, texelsConsumed, width - texelsConsumed);
            } else
                writeTexels(xTexelInSuperTile + texelsConsumed, texelsConsumed, widthInSuperTile);

            return;
        }
    } else
        texelsConsumed = 0;

    auto writeLastSuperTile = [&texelsConsumed, &writeTexels](unsigned widthToWrite) ALWAYS_INLINE_LAMBDA {
        if (widthToWrite > TileWidth) {
            unsigned fullTilesInSuperTileWidth = widthToWrite / TileWidth * TileWidth;
            unsigned i = 0;
            do {
                writeTexels(i, texelsConsumed, TileWidth);
                i += TileWidth;
                texelsConsumed += TileWidth;
            } while (i < fullTilesInSuperTileWidth);

            if (widthToWrite > fullTilesInSuperTileWidth)
                writeTexels(i, texelsConsumed, widthToWrite - fullTilesInSuperTileWidth);
        } else
            writeTexels(0, texelsConsumed, widthToWrite);
    };

    unsigned widthLeft = width - texelsConsumed;
    if (widthLeft >= SuperTileWidth) {
        unsigned fullSuperTilesWidth = widthLeft / SuperTileWidth * SuperTileWidth;
        do {
#if COMPILER(GCC)
#pragma GCC unroll 16
#endif
            for (unsigned i = 0; i < SuperTileWidth; i += TileWidth, texelsConsumed += TileWidth)
                writeTexels(i, texelsConsumed, TileWidth);

            texelsWithOffset += SuperTileTexels;
        } while (texelsConsumed < fullSuperTilesWidth);

        if (widthLeft > fullSuperTilesWidth) {
            widthLeft -= fullSuperTilesWidth;
            writeLastSuperTile(widthLeft);
        }
    } else
        writeLastSuperTile(widthLeft);
}

ALWAYS_INLINE static void copyColor(uint32_t* destination, const uint32_t* source, unsigned, unsigned size)
{
    // Runs at maximum tile width times.
#if COMPILER(GCC)
#pragma GCC unroll 4
#endif
    for (unsigned i = 0; i < size; ++i)
        destination[i] = *source;
}

ALWAYS_INLINE void VivanteSuperTiledTexture::writeLine(unsigned x, unsigned y, unsigned width, uint32_t color)
{
    writeLineInternal(x, y, width, &color, copyColor);
}

ALWAYS_INLINE static void copyColors(uint32_t* destination, const uint32_t* source, unsigned sourceOffset, unsigned size)
{
    memcpySpan(unsafeMakeSpan<uint32_t>(destination, size), unsafeMakeSpan<const uint32_t>(source + sourceOffset, size));
}

ALWAYS_INLINE void VivanteSuperTiledTexture::writeLine(unsigned x, unsigned y, unsigned width, const uint32_t* colors)
{
    writeLineInternal(x, y, width, colors, copyColors);
}

template<typename WriteFunction>
ALWAYS_INLINE void VivanteSuperTiledTexture::writeAreaInternal(unsigned x, unsigned y, unsigned width, unsigned height, const uint32_t* colors, WriteFunction&& writeFunction)
{
    unsigned yEnd = y + height;
    for (unsigned currentY = y; currentY < yEnd; ++currentY)
        writeLineInternal(x, currentY, width, colors + (currentY - y) * width, std::forward<WriteFunction>(writeFunction));
}

ALWAYS_INLINE void VivanteSuperTiledTexture::writeArea(unsigned x, unsigned y, unsigned width, unsigned height, uint32_t color)
{
    writeAreaInternal(x, y, width, height, &color, copyColor);
}

ALWAYS_INLINE void VivanteSuperTiledTexture::writeArea(unsigned x, unsigned y, unsigned width, unsigned height, const uint32_t* colors)
{
    writeAreaInternal(x, y, width, height, colors, copyColors);
}

ALWAYS_INLINE uint32_t* VivanteSuperTiledTexture::getTile(unsigned xTile, unsigned yTile) const
{
    unsigned xSuperTile = xTile / TilesInSuperTileWidth;
    unsigned ySuperTile = yTile / TilesInSuperTileWidth;
    unsigned skipSuperTiles = ySuperTile * m_superTilesInStride + xSuperTile;

    unsigned xTileInSuperTile = xTile % TilesInSuperTileWidth;
    unsigned yTileInSuperTile = yTile % TilesInSuperTileWidth;
    unsigned tileIndexInSuperTile = zCurveTileLUT()[yTileInSuperTile][xTileInSuperTile];

    return m_texels + skipSuperTiles * SuperTileTexels + tileIndexInSuperTile * TileTexels;
}

ALWAYS_INLINE void VivanteSuperTiledTexture::writeTile(unsigned xTile, unsigned yTile, uint32_t color)
{
    uint32_t* tile = getTile(xTile, yTile);
#if COMPILER(GCC)
#pragma GCC unroll 16
#endif
    for (unsigned i = 0; i < TileTexels; ++i)
        tile[i] = color;
}

ALWAYS_INLINE void VivanteSuperTiledTexture::writeTile(unsigned xTile, unsigned yTile, const uint32_t* colors)
{
    memcpySpan(unsafeMakeSpan<uint32_t>(getTile(xTile, yTile), TileTexels), unsafeMakeSpan<const uint32_t>(colors, TileTexels));
}

WTF_ALLOW_UNSAFE_BUFFER_USAGE_END

} // namespace WebCore

#endif // PLATFORM(WPE)
#endif // USE(GBM)
