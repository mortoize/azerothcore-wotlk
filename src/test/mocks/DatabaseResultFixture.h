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

#ifndef DATABASE_RESULT_FIXTURE_H
#define DATABASE_RESULT_FIXTURE_H

#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "QueryResult.h"

// Owns textual field storage; production readers still use the real Field/PreparedResultSet accessors.
class DatabaseResultFixture : public PreparedResultSet
{
public:
    explicit DatabaseResultFixture(std::vector<std::string> values, std::vector<DatabaseFieldTypes> types = {})
        : PreparedResultSet(nullptr, nullptr, 1, uint32(values.size())), _values(std::move(values))
    {
        m_fieldMetadata.resize(m_fieldCount);
        m_rows.resize(m_fieldCount);
        for (uint32 i = 0; i < m_fieldCount; ++i)
        {
            m_fieldMetadata[i].Index = i;
            m_fieldMetadata[i].Type = i < types.size() ? types[i] : DatabaseFieldTypes::Int64;
            m_rows[i].SetMetadata(&m_fieldMetadata[i]);
            m_rows[i].SetStructuredValue(_values[i].data(), uint32(_values[i].size()));
        }
    }

    static PreparedQueryResult Count(uint64 value)
    {
        return std::make_shared<DatabaseResultFixture>(std::vector<std::string>{std::to_string(value)});
    }

private:
    std::vector<std::string> _values;
};

#endif
