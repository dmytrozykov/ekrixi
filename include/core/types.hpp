#ifndef EKRIXI_CORE_TYPES_HPP
#define EKRIXI_CORE_TYPES_HPP

#include <cstdint>

namespace ekrixi::core
{

using I8 = std::int8_t;
using I16 = std::int16_t;
using I32 = std::int32_t;
using I64 = std::int64_t;

using U8 = std::uint8_t;
using U16 = std::uint16_t;
using U32 = std::uint32_t;
using U64 = std::uint64_t;

using F32 = float;
using F64 = double;

static_assert(sizeof(F32) == 4, "F32 must be 32 bits");
static_assert(sizeof(F64) == 8, "F64 must be 64 bits");

} // namespace ekrixi::core

#endif // EKRIXI_CORE_TYPES_HPP
