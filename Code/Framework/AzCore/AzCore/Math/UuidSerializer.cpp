/*
 * Copyright (c) Contributors to the Open 3D Engine Project.
 * For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#include <AzCore/Casting/numeric_cast.h>
#include <AzCore/Math/UuidSerializer.h>
#include <AzCore/Memory/SystemAllocator.h>
#include <AzCore/Serialization/Json/JsonSerialization.h>
#include <AzCore/Serialization/Json/StackedString.h>
#include <AzCore/std/string/string.h>

namespace AZ
{
    AZ_CLASS_ALLOCATOR_IMPL(JsonUuidSerializer, SystemAllocator);

    JsonUuidSerializer::MessageResult::MessageResult(AZStd::string_view message, JsonSerializationResult::ResultCode result)
        : m_message(message)
        , m_result(result)
    {
    }

    namespace
    {
        bool IsHexDigit(char c)
        {
            return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
        }

        // Matches \{[a-f0-9]{8}-?[a-f0-9]{4}-?[a-f0-9]{4}-?[a-f0-9]{4}-?[a-f0-9]{12}\} (case-insensitive)
        // without heap allocations or regex engine overhead.
        AZStd::string_view FindUuidToken(AZStd::string_view input)
        {
            constexpr size_t MinUuidLength = 34; // '{' + 32 hex chars + '}'
            constexpr size_t GroupLengths[] = { 8, 4, 4, 4, 12 };

            size_t searchPos = 0;
            while (searchPos + MinUuidLength <= input.size())
            {
                const size_t openPos = input.find('{', searchPos);
                if (openPos == AZStd::string_view::npos || openPos + MinUuidLength > input.size())
                {
                    return {};
                }

                size_t cursor = openPos + 1;
                bool matched = true;
                for (size_t groupIdx = 0; groupIdx < AZ_ARRAY_SIZE(GroupLengths); ++groupIdx)
                {
                    if (groupIdx > 0 && cursor < input.size() && input[cursor] == '-')
                    {
                        ++cursor;
                    }

                    const size_t groupLen = GroupLengths[groupIdx];
                    if (cursor + groupLen >= input.size())
                    {
                        matched = false;
                        break;
                    }

                    for (size_t i = 0; i < groupLen; ++i)
                    {
                        if (!IsHexDigit(input[cursor + i]))
                        {
                            matched = false;
                            break;
                        }
                    }

                    if (!matched)
                    {
                        break;
                    }
                    cursor += groupLen;
                }

                if (matched && cursor < input.size() && input[cursor] == '}')
                {
                    return input.substr(openPos, cursor - openPos + 1);
                }

                searchPos = openPos + 1;
            }

            return {};
        }
    } // namespace

    JsonUuidSerializer::JsonUuidSerializer()
        : m_zeroUuidString(AZ::Uuid::CreateNull().ToString<AZStd::string>())
        , m_zeroUuidStringNoDashes(AZ::Uuid::CreateNull().ToString<AZStd::string>(true, false))
    {
    }

    auto JsonUuidSerializer::GetOperationsFlags() const -> OperationFlags
    {
        return OperationFlags::InitializeNewInstance;
    }

    JsonSerializationResult::Result JsonUuidSerializer::Load(void* outputValue, const Uuid& outputValueTypeId,
        const rapidjson::Value& inputValue, JsonDeserializerContext& context)
    {
        MessageResult result = UnreportedLoad(outputValue, outputValueTypeId, inputValue);
        return context.Report(result.m_result, result.m_message);
    }

    JsonUuidSerializer::MessageResult JsonUuidSerializer::UnreportedLoad(void* outputValue, const Uuid& outputValueTypeId,
        const rapidjson::Value& inputValue)
    {
        namespace JSR = JsonSerializationResult; // Used remove name conflicts in AzCore in uber builds.

        AZ_Assert(azrtti_typeid<Uuid>() == outputValueTypeId,
            "Unable to deserialize Uuid to json because the provided type is %s",
            outputValueTypeId.ToString<AZStd::string>().c_str());
        AZ_UNUSED(outputValueTypeId);
        AZ_Assert(outputValue, "Expected a valid pointer to load from json value.");

        Uuid* valAsUuid = reinterpret_cast<Uuid*>(outputValue);

        if (IsExplicitDefault(inputValue) || (inputValue == m_zeroUuidString.c_str()) || (inputValue == m_zeroUuidStringNoDashes.c_str()))
        {
            *valAsUuid = AZ::Uuid::CreateNull();
            return MessageResult("Uuid value set to default of null.", JSR::ResultCode(JSR::Tasks::ReadField, JSR::Outcomes::DefaultsUsed));
        }

        switch (inputValue.GetType())
        {
        case rapidjson::kArrayType:
            [[fallthrough]];
        case rapidjson::kObjectType:
            [[fallthrough]];
        case rapidjson::kFalseType:
            [[fallthrough]];
        case rapidjson::kTrueType:
            [[fallthrough]];
        case rapidjson::kNumberType:
            [[fallthrough]];
        case rapidjson::kNullType:
            return MessageResult("Unsupported type. Uuids can only be read from strings.",
                JSR::ResultCode(JSR::Tasks::ReadField, JSR::Outcomes::Unsupported));

        case rapidjson::kStringType:
        {
            const AZStd::string_view inputView(inputValue.GetString(), inputValue.GetStringLength());
            const AZStd::string_view uuidToken = FindUuidToken(inputView);
            if (!uuidToken.empty())
            {
                AZ::Uuid temp = Uuid::CreateString(uuidToken.data(), uuidToken.size());
                if (temp.IsNull())
                {
                    return MessageResult("Failed to create uuid from string.",
                        JSR::ResultCode(JSR::Tasks::ReadField, JSR::Outcomes::Unsupported));
                }
                *valAsUuid = temp;
                return MessageResult("Successfully read uuid.", JSR::ResultCode(JSR::Tasks::ReadField, JSR::Outcomes::Success));
            }
            else
            {
                return MessageResult("No part of the string could be interpreted as a uuid.",
                    JSR::ResultCode(JSR::Tasks::ReadField, JSR::Outcomes::Unsupported));
            }
        }

        default:
            return MessageResult("Unknown json type encountered in Uuid.", JSR::ResultCode(JSR::Tasks::ReadField, JSR::Outcomes::Unknown));
        }
    }

    JsonSerializationResult::Result JsonUuidSerializer::Store(rapidjson::Value& outputValue, const void* inputValue, const void* defaultValue,
        const Uuid& valueTypeId, JsonSerializerContext& context)
    {
        MessageResult result = UnreportedStore(outputValue, inputValue, defaultValue, valueTypeId, context);
        return context.Report(result.m_result, result.m_message);
    }

    JsonUuidSerializer::MessageResult JsonUuidSerializer::UnreportedStore(rapidjson::Value& outputValue, const void* inputValue,
        const void* defaultValue, const Uuid& valueTypeId, JsonSerializerContext& context)
    {
        namespace JSR = JsonSerializationResult; // Used remove name conflicts in AzCore in uber builds.

        AZ_Assert(azrtti_typeid<Uuid>() == valueTypeId, "Unable to serialize Uuid to json because the provided type is %s",
            valueTypeId.ToString<AZStd::string>().c_str());
        AZ_UNUSED(valueTypeId);

        const Uuid& valAsUuid = *reinterpret_cast<const Uuid*>(inputValue);
        if (context.ShouldKeepDefaults() || !defaultValue || (valAsUuid != *reinterpret_cast<const Uuid*>(defaultValue)))
        {
            const AZ::Uuid::FixedString valAsString = valAsUuid.ToFixedString();
            outputValue.SetString(valAsString.c_str(), aznumeric_caster(valAsString.size()), context.GetJsonAllocator());
            return MessageResult("Uuid successfully stored.", JSR::ResultCode(JSR::Tasks::WriteValue, JSR::Outcomes::Success));
        }
        
        return MessageResult("Default Uuid used.", JSR::ResultCode(JSR::Tasks::WriteValue, JSR::Outcomes::DefaultsUsed));
    }
} // namespace AZ
