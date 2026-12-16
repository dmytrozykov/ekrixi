#ifndef EKRIXI_CONTENT_BLOCK_HPP
#define EKRIXI_CONTENT_BLOCK_HPP

#include <array>

#include "core/core.hpp"

namespace ekrixi::content
{

// Runtime block id. 0 is air; every other id is assigned by BlockRegistry when
// the block files are loaded, so ids are not stable across content changes.
using BlockId = core::U16;
constexpr BlockId kAir = 0;

// Order matters: even values are the positive direction of an axis and
// `value ^ 1` is the opposite face.
enum class Face : core::U8
{
    PosX,
    NegX,
    PosY,
    NegY,
    PosZ,
    NegZ,
};

constexpr int kFaceCount = 6;

// What a block looks like. Cubes fill their cell and go through the greedy
// mesher; a hexagonal prism (tree trunks) is drawn from its own records, see
// ChunkMeshData::hexData.
enum class BlockShape : core::U8
{
    Cube,
    HexPrism,
    // Small things lying in a cell, drawn from their own records (see
    // ChunkMeshData::propData): a pebble, a stick, a tuft of tall grass.
    Pebble,
    Stick,
    Grass,
};

constexpr bool isProp(BlockShape shape)
{
    return shape == BlockShape::Pebble || shape == BlockShape::Stick ||
           shape == BlockShape::Grass;
}

constexpr std::array<Face, kFaceCount> kAllFaces = {
    Face::PosX, Face::NegX, Face::PosY, Face::NegY, Face::PosZ, Face::NegZ};

constexpr Face opposite(Face face)
{
    return static_cast<Face>(static_cast<core::U8>(face) ^ 1U);
}

// 0 = X, 1 = Y, 2 = Z.
constexpr int axis(Face face)
{
    return static_cast<int>(static_cast<core::U8>(face) >> 1U);
}

constexpr bool isPositive(Face face)
{
    return (static_cast<core::U8>(face) & 1U) == 0U;
}

// Unit step toward the neighbouring block that touches `face`, indexed by axis.
constexpr std::array<int, 3> offset(Face face)
{
    std::array<int, 3> step{};
    step.at(static_cast<std::size_t>(axis(face))) = isPositive(face) ? 1 : -1;
    return step;
}

} // namespace ekrixi::content

#endif // EKRIXI_CONTENT_BLOCK_HPP
