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

#ifndef SCOPED_WORLD_MOCK_H
#define SCOPED_WORLD_MOCK_H

#include "World.h"
#include "WorldMock.h"

#include <memory>
#include <string>
#include <utility>

// Keep the world's test defaults alive through derived fixture cleanup as well as the test body.
class ScopedWorldMock
{
public:
    ScopedWorldMock() : Previous(std::move(sWorld))
    {
        auto world = std::make_unique<::testing::NiceMock<WorldMock>>();
        Mock = world.get();
        sWorld = std::move(world);
        static std::string const empty;
        ON_CALL(*Mock, GetDataPath()).WillByDefault(::testing::ReturnRef(empty));
        ON_CALL(*Mock, GetRealmName()).WillByDefault(::testing::ReturnRef(empty));
        ON_CALL(*Mock, GetDefaultDbcLocale()).WillByDefault(::testing::Return(LOCALE_enUS));
        ON_CALL(*Mock, getRate(::testing::_)).WillByDefault(::testing::Return(1.0f));
        ON_CALL(*Mock, getBoolConfig(::testing::_)).WillByDefault(::testing::Return(false));
        ON_CALL(*Mock, getIntConfig(::testing::_)).WillByDefault(::testing::Return(0u));
        ON_CALL(*Mock, getIntConfig(CONFIG_MAX_PLAYER_LEVEL)).WillByDefault(::testing::Return(80u));
        ON_CALL(*Mock, getFloatConfig(::testing::_)).WillByDefault(::testing::Return(0.0f));
        ON_CALL(*Mock, GetPlayerSecurityLimit()).WillByDefault(::testing::Return(SEC_PLAYER));
    }

    ~ScopedWorldMock() { sWorld = std::move(Previous); }
    ScopedWorldMock(ScopedWorldMock const&) = delete;
    ScopedWorldMock& operator=(ScopedWorldMock const&) = delete;
    WorldMock& Get() { return *Mock; }

private:
    std::unique_ptr<IWorld> Previous;
    WorldMock* Mock = nullptr;
};

#endif
