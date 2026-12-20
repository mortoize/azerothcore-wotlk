/*
 * This file is part of the AzerothCore Project. See AUTHORS file for Copyright information
 *
 * This program is free software; you can redistribute it and/or modify it
 * under the terms of the GNU General Public License as published by the
 * Free Software Foundation; either version 2 of the License, or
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

#ifndef AC_CHARACTER_ADMISSION_STATE_H
#define AC_CHARACTER_ADMISSION_STATE_H

#include <cstdint>
#include <map>
#include <mutex>
#include <optional>
#include <set>
#include <string>

namespace Acore
{
enum class AdmissionFailure
{
    None,
    Loading,
    Saving,
    Busy,
    Protected,
    Invalid
};

class CharacterAdmissionState
{
public:
    struct Token
    {
        std::uint64_t Resource = 0;
        std::uint64_t Generation = 0;
        bool Exclusive = false;
    };

    std::optional<Token> Share(std::uint64_t resource)
    {
        std::lock_guard lock(_mutex);
        auto found = _records.find(resource);
        if (!resource ||
            (found != _records.end() && (!found->second.Owner.empty() || !found->second.Protection.empty())))
            return std::nullopt;

        auto& record = _records[resource];
        if (!record.Generation)
            record.Generation = ++_generation;

        ++record.Readers;
        return Token{resource, record.Generation, false};
    }

    std::optional<Token> Acquire(std::uint64_t resource, std::string const& owner, AdmissionFailure& failure)
    {
        std::lock_guard lock(_mutex);
        if (!resource || owner.empty())
        {
            failure = AdmissionFailure::Invalid;
            return std::nullopt;
        }
        auto found = _records.find(resource);
        if (found != _records.end())
        {
            Record const& record = found->second;
            if (!record.Owner.empty())
                failure = AdmissionFailure::Busy;
            else if (!record.Protection.empty() && record.Protection != owner)
                failure = AdmissionFailure::Protected;
            else if (record.Readers)
                failure = AdmissionFailure::Loading;
            else
                failure = AdmissionFailure::None;

            if (failure != AdmissionFailure::None)
                return std::nullopt;
        }
        auto& record = _records[resource];
        record.Generation = ++_generation;
        record.Owner = owner;
        failure = AdmissionFailure::None;
        return Token{resource, record.Generation, true};
    }

    bool Valid(Token const& token) const
    {
        std::lock_guard lock(_mutex);
        auto const found = _records.find(token.Resource);
        return found != _records.end() && found->second.Generation == token.Generation &&
               (token.Exclusive
                    ? !found->second.Owner.empty()
                    : found->second.Readers && found->second.Owner.empty() && found->second.Protection.empty());
    }

    void Release(Token const& token)
    {
        std::lock_guard lock(_mutex);
        auto found = _records.find(token.Resource);
        if (found == _records.end() || found->second.Generation != token.Generation)
            return;

        auto& record = found->second;
        if (token.Exclusive)
            record.Owner.clear();
        else if (record.Readers)
            --record.Readers;

        if (!record.Readers && record.Owner.empty() && record.Protection.empty() && record.References.empty())
            _records.erase(found);
    }

    bool Protect(std::uint64_t resource, std::string const& owner)
    {
        std::lock_guard lock(_mutex);
        if (!resource || owner.empty())
            return false;

        auto found = _records.find(resource);
        if (found != _records.end() &&
            (found->second.Readers || (!found->second.Owner.empty() && found->second.Owner != owner) ||
             (!found->second.Protection.empty() && found->second.Protection != owner)))
            return false;

        auto& record = _records[resource];
        if (!record.Generation)
            record.Generation = ++_generation;

        record.Protection = owner;
        return true;
    }

    bool Unprotect(std::uint64_t resource, std::string const& owner)
    {
        std::lock_guard lock(_mutex);
        auto found = _records.find(resource);
        if (found == _records.end() || found->second.Protection != owner)
            return false;

        found->second.Protection.clear();
        if (!found->second.Readers && found->second.Owner.empty() && found->second.References.empty())
            _records.erase(found);

        return true;
    }

    bool Allowed(std::uint64_t resource, std::string const& owner = {}) const
    {
        std::lock_guard lock(_mutex);
        auto const found = _records.find(resource);
        return found == _records.end() || ((found->second.Owner.empty() || found->second.Owner == owner) &&
                                           (found->second.Protection.empty() || found->second.Protection == owner));
    }

    bool Reference(std::uint64_t resource, std::string const& owner)
    {
        std::lock_guard lock(_mutex);
        if (!resource || owner.empty())
            return false;

        auto& record = _records[resource];
        if (!record.Generation)
            record.Generation = ++_generation;

        record.References.insert(owner);
        return true;
    }

    bool Unreference(std::uint64_t resource, std::string const& owner)
    {
        std::lock_guard lock(_mutex);
        auto found = _records.find(resource);
        if (found == _records.end() || !found->second.References.erase(owner))
            return false;

        auto const& record = found->second;
        if (!record.Readers && record.Owner.empty() && record.Protection.empty() && record.References.empty())
            _records.erase(found);

        return true;
    }

    bool Referenced(std::uint64_t resource) const
    {
        std::lock_guard lock(_mutex);
        auto const found = _records.find(resource);
        return found != _records.end() && !found->second.References.empty();
    }

    bool Protected(std::uint64_t resource) const
    {
        std::lock_guard lock(_mutex);
        auto const found = _records.find(resource);
        return found != _records.end() && !found->second.Protection.empty();
    }

    bool HasReaders(std::uint64_t resource) const
    {
        std::lock_guard lock(_mutex);
        auto const found = _records.find(resource);
        return found != _records.end() && found->second.Readers != 0;
    }

    std::size_t Size() const
    {
        std::lock_guard lock(_mutex);
        return _records.size();
    }

private:
    struct Record
    {
        std::uint64_t Generation = 0;
        std::uint32_t Readers = 0;
        std::string Owner;
        std::string Protection;
        std::set<std::string> References;
    };
    mutable std::mutex _mutex;
    std::map<std::uint64_t, Record> _records;
    std::uint64_t _generation = 0;
};
}  // namespace Acore

#endif
