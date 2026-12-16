/**
 * Copyright (c) 2023-2026 Huawei Device Co., Ltd.
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 * http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#include "runtime/tooling/pt_default_lang_extension.h"

#include <optional>

#include "include/class.h"
#include "include/coretypes/array-inl.h"
#include "include/coretypes/line_string.h"
#include "include/object_header.h"
#include "include/hclass.h"
#include "libarkbase/utils/json_builder.h"
#include "libarkbase/utils/utf.h"
#include "runtime/mem/object_helpers-inl.h"
#include "runtime/include/coretypes/string.h"
#include "runtime/include/runtime.h"
#if defined(PANDA_WITH_ETS)
#include "plugins/ets/runtime/ets_execution_context.h"
#include "plugins/ets/runtime/ets_handle.h"
#include "plugins/ets/runtime/ets_handle_scope.h"
#include "plugins/ets/runtime/types/ets_base_enum.h"
#include "plugins/ets/runtime/types/ets_bigint.h"
#include "plugins/ets/runtime/types/ets_box_primitive.h"
#include "plugins/ets/runtime/types/ets_box_primitive-inl.h"
#include "plugins/ets/runtime/types/ets_class.h"
#include "plugins/ets/runtime/types/ets_map.h"
#include "plugins/ets/runtime/types/ets_object.h"
#include "plugins/ets/runtime/types/ets_primitives.h"
#include "plugins/ets/runtime/types/ets_string.h"
#endif
#include "runtime/tooling/bigint_helper.h"

namespace ark::tooling {

static TypedValue GetArrayElementValueStatic(const coretypes::Array &array, size_t offset, panda_file::Type type)
{
    switch (type.GetId()) {
        case panda_file::Type::TypeId::INVALID:
            return TypedValue::Invalid();
        case panda_file::Type::TypeId::VOID:
            return TypedValue::Void();
        case panda_file::Type::TypeId::U1:
            return TypedValue::U1(array.GetPrimitive<uint8_t>(offset) != 0);
        case panda_file::Type::TypeId::I8:
            return TypedValue::I8(array.GetPrimitive<int8_t>(offset));
        case panda_file::Type::TypeId::U8:
            return TypedValue::U8(array.GetPrimitive<uint8_t>(offset));
        case panda_file::Type::TypeId::I16:
            return TypedValue::I16(array.GetPrimitive<int16_t>(offset));
        case panda_file::Type::TypeId::U16:
            return TypedValue::U16(array.GetPrimitive<uint16_t>(offset));
        case panda_file::Type::TypeId::I32:
            return TypedValue::I32(array.GetPrimitive<int32_t>(offset));
        case panda_file::Type::TypeId::U32:
            return TypedValue::U32(array.GetPrimitive<uint32_t>(offset));
        case panda_file::Type::TypeId::F32:
            return TypedValue::F32(array.GetPrimitive<float>(offset));
        case panda_file::Type::TypeId::F64:
            return TypedValue::F64(array.GetPrimitive<double>(offset));
        case panda_file::Type::TypeId::I64:
            return TypedValue::I64(array.GetPrimitive<int64_t>(offset));
        case panda_file::Type::TypeId::U64:
            return TypedValue::U64(array.GetPrimitive<uint64_t>(offset));
        case panda_file::Type::TypeId::REFERENCE:
            return TypedValue::Reference(array.GetObject(offset));
        case panda_file::Type::TypeId::TAGGED:
        default:
            UNREACHABLE();
    }
    UNREACHABLE();
}

template <typename T>
static TypedValue GetFieldValueStatic(T object, const Field &field)
{
    switch (field.GetType().GetId()) {
        case panda_file::Type::TypeId::INVALID:
            return TypedValue::Invalid();
        case panda_file::Type::TypeId::VOID:
            return TypedValue::Void();
        case panda_file::Type::TypeId::U1:
            return TypedValue::U1(object->template GetFieldPrimitive<uint8_t>(field.GetOffset()) != 0);
        case panda_file::Type::TypeId::I8:
            return TypedValue::I8(object->template GetFieldPrimitive<int8_t>(field.GetOffset()));
        case panda_file::Type::TypeId::U8:
            return TypedValue::U8(object->template GetFieldPrimitive<uint8_t>(field.GetOffset()));
        case panda_file::Type::TypeId::I16:
            return TypedValue::I16(object->template GetFieldPrimitive<int16_t>(field.GetOffset()));
        case panda_file::Type::TypeId::U16:
            return TypedValue::U16(object->template GetFieldPrimitive<uint16_t>(field.GetOffset()));
        case panda_file::Type::TypeId::I32:
            return TypedValue::I32(object->template GetFieldPrimitive<int32_t>(field.GetOffset()));
        case panda_file::Type::TypeId::U32:
            return TypedValue::U32(object->template GetFieldPrimitive<uint32_t>(field.GetOffset()));
        case panda_file::Type::TypeId::F32:
            return TypedValue::F32(object->template GetFieldPrimitive<float>(field.GetOffset()));
        case panda_file::Type::TypeId::F64:
            return TypedValue::F64(object->template GetFieldPrimitive<double>(field.GetOffset()));
        case panda_file::Type::TypeId::I64:
            return TypedValue::I64(object->template GetFieldPrimitive<int64_t>(field.GetOffset()));
        case panda_file::Type::TypeId::U64:
            return TypedValue::U64(object->template GetFieldPrimitive<uint64_t>(field.GetOffset()));
        case panda_file::Type::TypeId::REFERENCE:
            return TypedValue::Reference(object->GetFieldObject(field.GetOffset()));
        case panda_file::Type::TypeId::TAGGED:
        default:
            UNREACHABLE();
    }
    UNREACHABLE();
}

std::string PtStaticDefaultExtension::GetClassName(const ObjectHeader *object)
{
    return object->ClassAddr<Class>()->GetName();
}

std::optional<std::string> PtStaticDefaultExtension::GetAsString(const ObjectHeader *object)
{
    if (!object->ClassAddr<Class>()->IsStringClass()) {
        return {};
    }

    std::string value;

    auto string = coretypes::String::Cast(const_cast<ObjectHeader *>(object));
    for (auto index = 0U; index < string->GetLength(); ++index) {
        value.push_back(string->At(index));
    }
    return value;
}

std::optional<size_t> PtStaticDefaultExtension::GetLengthIfArray(const ObjectHeader *object)
{
    if (!object->ClassAddr<Class>()->IsArrayClass()) {
        return {};
    }
    return coretypes::Array::Cast(const_cast<ObjectHeader *>(object))->GetLength();
}

std::optional<std::string> PtStaticDefaultExtension::GetAsBigIntString([[maybe_unused]] const ObjectHeader *object)
{
#if defined(PANDA_WITH_ETS)
    auto cls = object->ClassAddr<Class>();
    if (cls == nullptr) {
        return {};
    }
    auto className = GetClassName(object);
    if (className != ETS_BIGINT_CLASSNAME) {
        return {};
    }
    auto *etsBigInt = reinterpret_cast<const ark::ets::EtsBigInt *>(object);
    auto sign = etsBigInt->GetSign();
    auto *bytes = etsBigInt->GetBytes();
    if (bytes == nullptr || bytes->GetLength() == 0) {
        return "0n";
    }
    auto length = bytes->GetLength();
    std::vector<uint32_t> bytesVec;
    bytesVec.reserve(length);
    for (size_t i = 0; i < length; i++) {
        bytesVec.push_back(static_cast<uint32_t>(bytes->Get(i)));
    }
    return BigIntBytesToDecimalString(bytesVec, sign);
#else
    return {};
#endif
}

#if defined(PANDA_WITH_ETS)
template <typename T>
static std::optional<TypedValue> UnboxToTypedValue(const ObjectHeader *object)
{
    auto val = ark::ets::EtsBoxPrimitive<T>::Unbox(
        const_cast<ark::ets::EtsObject *>(reinterpret_cast<const ark::ets::EtsObject *>(object)));
    if constexpr (std::is_same_v<T, ark::ets::EtsBoolean>) {
        return TypedValue::U1(val);
    } else if constexpr (std::is_same_v<T, ark::ets::EtsByte>) {
        return TypedValue::I8(val);
    } else if constexpr (std::is_same_v<T, ark::ets::EtsChar>) {
        return TypedValue::U16(val);
    } else if constexpr (std::is_same_v<T, ark::ets::EtsShort>) {
        return TypedValue::I16(val);
    } else if constexpr (std::is_same_v<T, ark::ets::EtsInt>) {
        return TypedValue::I32(val);
    } else if constexpr (std::is_same_v<T, ark::ets::EtsLong>) {
        return TypedValue::I64(val);
    } else if constexpr (std::is_same_v<T, ark::ets::EtsFloat>) {
        return TypedValue::F32(val);
    } else if constexpr (std::is_same_v<T, ark::ets::EtsDouble>) {
        return TypedValue::F64(val);
    }
    return {};
}
#endif

std::optional<TypedValue> PtStaticDefaultExtension::GetBoxedPrimitiveValue([[maybe_unused]] const ObjectHeader *object)
{
#if defined(PANDA_WITH_ETS)
    auto *etsClass = ark::ets::EtsClass::FromRuntimeClass(object->ClassAddr<Class>());
    if (etsClass == nullptr || !etsClass->IsBoxed()) {
        return {};
    }
    switch (etsClass->GetBoxedType()) {
        case ark::ets::EtsClass::BoxedType::BOOLEAN:
            return UnboxToTypedValue<ark::ets::EtsBoolean>(object);
        case ark::ets::EtsClass::BoxedType::BYTE:
            return UnboxToTypedValue<ark::ets::EtsByte>(object);
        case ark::ets::EtsClass::BoxedType::CHAR:
            return UnboxToTypedValue<ark::ets::EtsChar>(object);
        case ark::ets::EtsClass::BoxedType::SHORT:
            return UnboxToTypedValue<ark::ets::EtsShort>(object);
        case ark::ets::EtsClass::BoxedType::INT:
            return UnboxToTypedValue<ark::ets::EtsInt>(object);
        case ark::ets::EtsClass::BoxedType::LONG:
            return UnboxToTypedValue<ark::ets::EtsLong>(object);
        case ark::ets::EtsClass::BoxedType::FLOAT:
            return UnboxToTypedValue<ark::ets::EtsFloat>(object);
        case ark::ets::EtsClass::BoxedType::DOUBLE:
            return UnboxToTypedValue<ark::ets::EtsDouble>(object);
    }
#endif
    return {};
}

std::optional<TypedValue> PtStaticDefaultExtension::GetEnumValue([[maybe_unused]] const ObjectHeader *object)
{
#if defined(PANDA_WITH_ETS)
    auto *etsClass = ark::ets::EtsClass::FromRuntimeClass(object->ClassAddr<Class>());
    if (etsClass == nullptr || !etsClass->IsEtsEnum()) {
        return {};
    }
    auto *enumObj = ark::ets::EtsBaseEnum::FromEtsObject(
        const_cast<ark::ets::EtsObject *>(reinterpret_cast<const ark::ets::EtsObject *>(object)));
    auto *valueObj = enumObj->GetValue();
    if (valueObj == nullptr) {
        return {};
    }
    return GetBoxedPrimitiveValue(valueObj->GetCoreType());
#else
    return {};
#endif
}

#if defined(PANDA_WITH_ETS)
static std::optional<std::string> RecordKeyToString(ark::ets::EtsExecutionContext *executionCtx,
                                                    ark::ets::EtsHandle<ark::ets::EtsObject> &key)
{
    auto *keyObj = key.GetPtr();
    if (keyObj == nullptr) {
        return "null";
    }
    auto *klass = keyObj->GetClass();
    if (klass->IsStringClass()) {
        auto utf8 = ark::ets::EtsString::FromEtsObject(keyObj)->GetUtf8();
        return std::string(utf8.data(), utf8.size());
    }
    if (klass->IsEtsEnum()) {
        ark::ets::EtsHandle<ark::ets::EtsObject> enumValue(executionCtx,
                                                           ark::ets::EtsBaseEnum::FromEtsObject(keyObj)->GetValue());
        if (enumValue.GetPtr() == nullptr) {
            return {};
        }
        return RecordKeyToString(executionCtx, enumValue);
    }
    if (klass->IsBoxed()) {
        auto *obj = keyObj->GetCoreType();
        switch (klass->GetBoxedType()) {
            case ark::ets::EtsClass::BoxedType::BOOLEAN:
                return UnboxToTypedValue<ark::ets::EtsBoolean>(obj).value().GetAsU1() ? "true" : "false";
            case ark::ets::EtsClass::BoxedType::BYTE:
                return std::to_string(UnboxToTypedValue<ark::ets::EtsByte>(obj).value().GetAsI8());
            case ark::ets::EtsClass::BoxedType::CHAR: {
                auto utf8Char =
                    utf::ConvertUtf16ToUtf8(UnboxToTypedValue<ark::ets::EtsChar>(obj).value().GetAsU16(), 0, false);
                return std::string(reinterpret_cast<const char *>(utf8Char.ch.data()), utf8Char.n);
            }
            case ark::ets::EtsClass::BoxedType::SHORT:
                return std::to_string(UnboxToTypedValue<ark::ets::EtsShort>(obj).value().GetAsI16());
            case ark::ets::EtsClass::BoxedType::INT:
                return std::to_string(UnboxToTypedValue<ark::ets::EtsInt>(obj).value().GetAsI32());
            case ark::ets::EtsClass::BoxedType::LONG:
                return std::to_string(UnboxToTypedValue<ark::ets::EtsLong>(obj).value().GetAsI64());
            case ark::ets::EtsClass::BoxedType::FLOAT:
                return ShortestDecimalString(UnboxToTypedValue<ark::ets::EtsFloat>(obj).value().GetAsF32());
            case ark::ets::EtsClass::BoxedType::DOUBLE:
                return ShortestDecimalString(UnboxToTypedValue<ark::ets::EtsDouble>(obj).value().GetAsF64());
        }
        UNREACHABLE();
    }
    return {};
}

static TypedValue RecordValueToTypedValue(ark::ets::EtsHandle<ark::ets::EtsObject> &value)
{
    auto *valueObj = value.GetPtr();
    if (valueObj == nullptr) {
        return TypedValue::Reference(nullptr);
    }
    auto *klass = valueObj->GetClass();
    auto *obj = valueObj->GetCoreType();
    if (!klass->IsBoxed()) {
        return TypedValue::Reference(obj);
    }
    switch (klass->GetBoxedType()) {
        case ark::ets::EtsClass::BoxedType::BOOLEAN:
            return UnboxToTypedValue<ark::ets::EtsBoolean>(obj).value();
        case ark::ets::EtsClass::BoxedType::BYTE:
            return UnboxToTypedValue<ark::ets::EtsByte>(obj).value();
        case ark::ets::EtsClass::BoxedType::CHAR:
            return UnboxToTypedValue<ark::ets::EtsChar>(obj).value();
        case ark::ets::EtsClass::BoxedType::SHORT:
            return UnboxToTypedValue<ark::ets::EtsShort>(obj).value();
        case ark::ets::EtsClass::BoxedType::INT:
            return UnboxToTypedValue<ark::ets::EtsInt>(obj).value();
        case ark::ets::EtsClass::BoxedType::LONG:
            return UnboxToTypedValue<ark::ets::EtsLong>(obj).value();
        case ark::ets::EtsClass::BoxedType::FLOAT:
            return UnboxToTypedValue<ark::ets::EtsFloat>(obj).value();
        case ark::ets::EtsClass::BoxedType::DOUBLE:
            return UnboxToTypedValue<ark::ets::EtsDouble>(obj).value();
    }
    UNREACHABLE();
}
#endif

void PtStaticDefaultExtension::EnumerateRecordProperties([[maybe_unused]] const ObjectHeader *object,
                                                         [[maybe_unused]] const PropertyHandler &handler)
{
#if defined(PANDA_WITH_ETS)
    auto *executionCtx = ark::ets::EtsExecutionContext::GetCurrent();
    ark::ets::EtsHandleScope scope(executionCtx);
    ark::ets::EtsHandle<ark::ets::EtsStdCoreMap> map(
        executionCtx, reinterpret_cast<ark::ets::EtsStdCoreMap *>(const_cast<ObjectHeader *>(object)));
    for (auto idx = map->GetFirstIdx(executionCtx); idx != ark::ets::EtsStdCoreMap::MAP_IDX_END;
         idx = map->GetNextIdx(executionCtx, idx)) {
        ark::ets::EtsHandle<ark::ets::EtsObject> key(executionCtx, map->GetKey(executionCtx, idx));
        ark::ets::EtsHandle<ark::ets::EtsObject> value(executionCtx, map->GetValue(executionCtx, idx));
        auto name = RecordKeyToString(executionCtx, key);
        if (name.has_value()) {
            handler(*name, RecordValueToTypedValue(value), false, false);
        }
    }
#endif
}

void PtStaticDefaultExtension::EnumerateProperties(const ObjectHeader *object, const PropertyHandler &handler)
{
    ASSERT(object != nullptr);
    auto cls = object->ClassAddr<Class>();
    ASSERT(cls != nullptr);
    if (cls->IsArrayClass()) {
        auto &array = *coretypes::Array::Cast(const_cast<ObjectHeader *>(object));
        auto type = cls->GetComponentType()->GetType();
        for (auto index = 0U; index < array.GetLength(); ++index) {
            auto offset = index * cls->GetComponentSize();
            handler(std::to_string(index), GetArrayElementValueStatic(array, offset, type), false, false);
        }
    } else if (cls->IsClassClass()) {
        auto runtimeCls = ark::Class::FromClassObject(object);
        ASSERT(runtimeCls != nullptr);
        for (auto &field : runtimeCls->GetStaticFields()) {
            handler(utf::Mutf8AsCString(field.GetName().data), GetFieldValueStatic(runtimeCls, field), field.IsFinal(),
                    false);
        }
    } else {
        // std.core.BigInt will be displayed as a single number, not its internal structure
        auto className = GetClassName(object);
        if (className == ETS_BIGINT_CLASSNAME) {
            return;
        }
        if (className == ETS_RECORD_CLASSNAME) {
            // Records are displayed as key-value pairs instead of the internal hash table fields.
            EnumerateRecordProperties(object, handler);
            return;
        }
        do {
            for (const auto &field : cls->GetInstanceFields()) {
                handler(utf::Mutf8AsCString(field.GetName().data), GetFieldValueStatic(object, field), field.IsFinal(),
                        false);
            }
            cls = cls->GetBase();
        } while (cls != nullptr);
    }
}

void PtStaticDefaultExtension::EnumerateGlobals(const PropertyHandler &handler)
{
    auto classLinkerExtension = Runtime::GetCurrent()->GetClassLinker()->GetExtension(lang_);
    ASSERT(classLinkerExtension != nullptr);
    classLinkerExtension->EnumerateClasses([&handler](auto cls) {
        if (cls->IsInitialized() && cls->GetNumStaticFields() > 0) {
            handler(cls->GetName(), TypedValue::Reference(cls->GetManagedObject()), false, false);
        }
        return true;
    });
}

std::string PtDynamicDefaultExtension::GetClassName(const ObjectHeader *object)
{
    if (object->ClassAddr<HClass>()->IsString()) {
        return "String object";
    }
    return "Dynamic object";
}

std::optional<std::string> PtDynamicDefaultExtension::GetAsString([[maybe_unused]] const ObjectHeader *object)
{
    return {};
}

std::optional<size_t> PtDynamicDefaultExtension::GetLengthIfArray(const ObjectHeader *object)
{
    if (!object->ClassAddr<HClass>()->IsArray()) {
        return {};
    }
    auto length = coretypes::Array::Cast(const_cast<ObjectHeader *>(object))->GetLength();
    return length;
}

void PtDynamicDefaultExtension::EnumerateProperties(const ObjectHeader *object, const PropertyHandler &handler)
{
    ASSERT(object != nullptr);
    auto *cls = object->ClassAddr<HClass>();
    ASSERT(cls != nullptr);
    if (cls->IsNativePointer() || cls->IsString()) {
        return;
    }

    if (cls->IsArray()) {
        auto &array = *coretypes::Array::Cast(const_cast<ObjectHeader *>(object));
        ArraySizeT arrayLength = array.GetLength();
        for (coretypes::ArraySizeT i = 0; i < arrayLength; i++) {
            TaggedValue arrayElement(array.Get<TaggedType, false, true>(i));
            handler(std::to_string(i), TypedValue::Tagged(arrayElement), false, false);
        }
    } else if (cls->IsHClass()) {
        auto dataOffset = sizeof(ObjectHeader) + sizeof(HClass);
        auto objBodySize = cls->GetObjectSize() - dataOffset;
        ASSERT(objBodySize % TaggedValue::TaggedTypeSize() == 0);
        auto numOfFields = objBodySize / TaggedValue::TaggedTypeSize();
        for (size_t i = 0; i < numOfFields; i++) {
            auto fieldOffset = dataOffset + i * TaggedValue::TaggedTypeSize();
            auto taggedValue = ObjectAccessor::GetDynValue<TaggedValue>(object, fieldOffset);
            handler(std::to_string(i), TypedValue::Tagged(taggedValue), false, false);
        }
    } else {
        uint32_t objBodySize = cls->GetObjectSize() - ObjectHeader::ObjectHeaderSize();
        ASSERT(objBodySize % TaggedValue::TaggedTypeSize() == 0);
        uint32_t numOfFields = objBodySize / TaggedValue::TaggedTypeSize();
        size_t dataOffset = ObjectHeader::ObjectHeaderSize();
        for (uint32_t i = 0; i < numOfFields; i++) {
            size_t fieldOffset = dataOffset + i * TaggedValue::TaggedTypeSize();
            if (cls->IsNativeField(fieldOffset)) {
                continue;
            }
            auto taggedValue = ObjectAccessor::GetDynValue<TaggedValue>(object, fieldOffset);
            handler(std::to_string(i), TypedValue::Tagged(taggedValue), false, false);
        }
    }
}
}  // namespace ark::tooling
