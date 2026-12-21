/*
 * This file is part of the AzerothCore Project. See AUTHORS file for Copyright information
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful, but WITHOUT
 * ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or
 * FITNESS FOR A PARTICULAR PURPOSE. See the GNU General Public License for
 * more details.
 *
 * You should have received a copy of the GNU General Public License along
 * with this program. If not, see <http://www.gnu.org/licenses/>.
 */

#include "ByteBuffer.h"

#include <gtest/gtest.h>

namespace
{
    uint8 const WireScalars[] = {0xEE, 0x34, 0x12, 0x78, 0x56, 0x34, 0x12, 0xEF, 0xCD, 0xAB, 0x89, 0x67, 0x45, 0x23,
                                 0x01, 0x00, 0x00, 0x60, 0x40, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x02, 0xC0};
}

TEST(ByteBufferAlignmentTest, OddOffsetsKeepWireScalarValuesAndCursor)
{
    ByteBuffer buffer;
    buffer.append(WireScalars, sizeof(WireScalars));
    uint8 marker = 0;
    uint16 small = 0;
    uint32 medium = 0;
    uint64 large = 0;
    float single = 0;
    double real = 0;
    buffer >> marker >> small >> medium >> large >> single >> real;
    EXPECT_EQ(marker, 0xEEu);
    EXPECT_EQ(small, 0x1234u);
    EXPECT_EQ(medium, 0x12345678u);
    EXPECT_EQ(large, 0x0123456789ABCDEFuLL);
    EXPECT_FLOAT_EQ(single, 3.5f);
    EXPECT_DOUBLE_EQ(real, -2.25);
    EXPECT_EQ(buffer.rpos(), sizeof(WireScalars));
}

TEST(ByteBufferAlignmentTest, PositionalReadsAndBoundsDoNotMoveCursor)
{
    ByteBuffer buffer;
    buffer.append(WireScalars, sizeof(WireScalars));
    buffer.rpos(7);
    EXPECT_EQ(buffer.read<uint16>(1), 0x1234u);
    EXPECT_EQ(buffer.read<uint32>(3), 0x12345678u);
    EXPECT_EQ(buffer.read<uint64>(7), 0x0123456789ABCDEFuLL);
    EXPECT_FLOAT_EQ(buffer.read<float>(15), 3.5f);
    EXPECT_DOUBLE_EQ(buffer.read<double>(19), -2.25);
    EXPECT_EQ(buffer.rpos(), 7u);
    EXPECT_THROW(static_cast<void>(buffer.read<uint64>(buffer.size() - 1)), ByteBufferPositionException);
    EXPECT_EQ(buffer.rpos(), 7u);
    buffer.rpos(buffer.size() - 1);
    EXPECT_THROW(buffer.read<uint64>(), ByteBufferPositionException);
    EXPECT_EQ(buffer.rpos(), buffer.size() - 1);
}
