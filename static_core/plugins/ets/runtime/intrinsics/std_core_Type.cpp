/**
 * Copyright (c) 2021-2026 Huawei Device Co., Ltd.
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

#include <cstdint>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include "libarkfile/class_data_accessor.h"
#include "libarkfile/file.h"
#include "handle_scope.h"
#include "include/coretypes/class.h"
#include "include/mem/panda_string.h"
#include "include/mtmanaged_thread.h"
#include "include/object_header.h"
#include "intrinsics.h"
#include "libarkbase/macros.h"
#include "libarkbase/mem/mem.h"
#include "mem/vm_handle.h"
#include "libarkfile/modifiers.h"
#include "plugins/ets/runtime/ets_panda_file_items.h"
#include "plugins/ets/runtime/ets_vm.h"
#include "plugins/ets/runtime/ets_execution_context.h"
#include "plugins/ets/runtime/ets_exceptions.h"
#include "plugins/ets/runtime/ets_platform_types.h"
#include "plugins/ets/runtime/ets_utils.h"
#include "plugins/ets/runtime/types/ets_object.h"
#include "plugins/ets/runtime/types/ets_string.h"
#include "plugins/ets/runtime/ets_annotation.h"
#include "types/ets_array.h"
#include "types/ets_box_primitive-inl.h"
#include "types/ets_class.h"
#include "types/ets_field.h"
#include "types/ets_method.h"
#include "types/ets_primitives.h"
#include "types/ets_runtime_linker.h"
#include "types/ets_type.h"
#include "types/ets_type_comptime_traits.h"
#include "types/ets_typeapi.h"
#include "types/ets_typeapi_field.h"
#include "types/ets_typeapi_method.h"
#include "types/ets_typeapi_parameter.h"

namespace ark::ets::intrinsics {

static EtsByte GetRefTypeKind(const EtsClass *refType)
{
    EtsByte result;

    if (refType->IsBoxed()) {
        const auto *runtimeClass = refType;
        auto ptypes = PlatformTypes(EtsExecutionContext::GetCurrent());
        if (runtimeClass == ptypes->coreBoolean) {
            result = static_cast<EtsByte>(EtsTypeAPIKind::BOOLEAN);
        } else if (runtimeClass == ptypes->coreByte) {
            result = static_cast<EtsByte>(EtsTypeAPIKind::BYTE);
        } else if (runtimeClass == ptypes->coreChar) {
            result = static_cast<EtsByte>(EtsTypeAPIKind::CHAR);
        } else if (runtimeClass == ptypes->coreShort) {
            result = static_cast<EtsByte>(EtsTypeAPIKind::SHORT);
        } else if (runtimeClass == ptypes->coreInt) {
            result = static_cast<EtsByte>(EtsTypeAPIKind::INT);
        } else if (runtimeClass == ptypes->coreLong) {
            result = static_cast<EtsByte>(EtsTypeAPIKind::LONG);
        } else if (runtimeClass == ptypes->coreFloat) {
            result = static_cast<EtsByte>(EtsTypeAPIKind::FLOAT);
        } else if (runtimeClass == ptypes->coreDouble) {
            result = static_cast<EtsByte>(EtsTypeAPIKind::DOUBLE);
        } else {
            UNREACHABLE();
        }
    } else if (refType->IsFunction()) {
        result = static_cast<EtsByte>(EtsTypeAPIKind::FUNCTIONAL);
    } else if (refType->IsInterface()) {
        result = static_cast<EtsByte>(EtsTypeAPIKind::INTERFACE);
    } else if (refType->IsArrayClass()) {
        result = static_cast<EtsByte>(EtsTypeAPIKind::ARRAY);
    } else if (refType->IsStringClass()) {
        result = static_cast<EtsByte>(EtsTypeAPIKind::STRING);
    } else if (refType->IsNullValue()) {
        result = static_cast<EtsByte>(EtsTypeAPIKind::NUL);
    } else if (refType->IsUnionClass()) {
        result = static_cast<EtsByte>(EtsTypeAPIKind::UNION);
    } else {
        // NOTE(vpukhov): EtsTypeAPIKind:: TUPLE are not implemented
        ASSERT(refType->IsClass());
        result = static_cast<EtsByte>(EtsTypeAPIKind::CLASS);
    }
    return result;
}

static EtsByte GetValTypeKind(EtsValueTypeDesc td)
{
    EtsByte kind;
    switch (td) {
        case EtsValueTypeDesc::BOOLEAN:
            kind = static_cast<uint8_t>(EtsTypeAPIKind::BOOLEAN) | static_cast<uint8_t>(ETS_TYPE_KIND_VALUE_MASK);
            break;
        case EtsValueTypeDesc::BYTE:
            kind = static_cast<uint8_t>(EtsTypeAPIKind::BYTE) | static_cast<uint8_t>(ETS_TYPE_KIND_VALUE_MASK);
            break;
        case EtsValueTypeDesc::CHAR:
            kind = static_cast<uint8_t>(EtsTypeAPIKind::CHAR) | static_cast<uint8_t>(ETS_TYPE_KIND_VALUE_MASK);
            break;
        case EtsValueTypeDesc::SHORT:
            kind = static_cast<uint8_t>(EtsTypeAPIKind::SHORT) | static_cast<uint8_t>(ETS_TYPE_KIND_VALUE_MASK);
            break;
        case EtsValueTypeDesc::INT:
            kind = static_cast<uint8_t>(EtsTypeAPIKind::INT) | static_cast<uint8_t>(ETS_TYPE_KIND_VALUE_MASK);
            break;
        case EtsValueTypeDesc::LONG:
            kind = static_cast<uint8_t>(EtsTypeAPIKind::LONG) | static_cast<uint8_t>(ETS_TYPE_KIND_VALUE_MASK);
            break;
        case EtsValueTypeDesc::FLOAT:
            kind = static_cast<uint8_t>(EtsTypeAPIKind::FLOAT) | static_cast<uint8_t>(ETS_TYPE_KIND_VALUE_MASK);
            break;
        case EtsValueTypeDesc::DOUBLE:
            kind = static_cast<uint8_t>(EtsTypeAPIKind::DOUBLE) | static_cast<uint8_t>(ETS_TYPE_KIND_VALUE_MASK);
            break;
        default:
            kind = static_cast<EtsByte>(EtsTypeAPIKind::NONE);
    }
    return kind;
}

EtsClass *TypeAPIGetClass(EtsString *td, EtsRuntimeLinker *contextLinker)
{
    if (UNLIKELY(td == nullptr)) {
        ThrowNullPointerException();
        return nullptr;
    }
    if (UNLIKELY(contextLinker == nullptr)) {
        ThrowNullPointerException();
        return nullptr;
    }
    auto typeDesc = td->GetMutf8();
    auto *klass = PandaEtsVM::GetCurrent()->GetClassLinker()->GetClass(typeDesc.c_str(), true,
                                                                       contextLinker->GetClassLinkerContext());
    auto *executionCtx = EtsExecutionContext::GetCurrent();
    ASSERT(executionCtx != nullptr);
    if (executionCtx->GetMT()->HasPendingException()) {
        ASSERT(klass == nullptr);
        executionCtx->GetMT()->ClearException();
    }
    // Note that Type API does not initialize the class
    return klass;
}

EtsByte TypeAPIGetTypeKind(EtsString *td, EtsRuntimeLinker *contextLinker)
{
    if (UNLIKELY(td == nullptr)) {
        ThrowNullPointerException();
        return 0;
    }
    auto typeDesc = td->GetMutf8();
    if (typeDesc.empty()) {
        return static_cast<EtsByte>(EtsTypeAPIKind::NONE);
    }
    // Is Undefined?
    if (typeDesc == TYPE_API_UNDEFINED_TYPE_DESC) {
        return static_cast<EtsByte>(EtsTypeAPIKind::UNDEFINED);
    }
    // Is Function for methods, because currently there is no representation of them in runtime
    if (typeDesc[0] == METHOD_PREFIX) {
        return static_cast<EtsByte>(EtsTypeAPIKind::METHOD);
    }
    // Is machine-level void
    if (typeDesc[0] == VOID_PRIMITIVE_TYPE_DESC) {
        return static_cast<EtsByte>(EtsTypeAPIKind::VOID);
    }
    // Is RefType?
    if (typeDesc[0] == CLASS_TYPE_PREFIX || typeDesc[0] == ARRAY_TYPE_PREFIX ||
        typeDesc[0] == UNION_OR_ENUM_TYPE_PREFIX) {
        auto *refType = TypeAPIGetClass(td, contextLinker);
        if (refType == nullptr) {
            return static_cast<EtsByte>(EtsTypeAPIKind::NONE);
        }
        return GetRefTypeKind(refType);
    }
    // Is ValueType?
    return GetValTypeKind(static_cast<EtsValueTypeDesc>(typeDesc[0]));
}

EtsBoolean TypeAPIIsValueType(EtsString *td, EtsRuntimeLinker *contextLinker)
{
    // NOTE(shumilov-petr): Add td is valid check
    return static_cast<EtsBoolean>(!((static_cast<uint8_t>(TypeAPIGetTypeKind(td, contextLinker)) &
                                      static_cast<uint8_t>(ETS_TYPE_KIND_VALUE_MASK)) == 0));
}

EtsString *TypeAPIGetNullTypeDescriptor()
{
    auto *executionCtx = EtsExecutionContext::GetCurrent();
    ASSERT(executionCtx != nullptr);
    const auto *nullObject = EtsObject::FromCoreType(executionCtx->GetNullValue());
    return EtsString::CreateFromMUtf8(nullObject->GetClass()->GetDescriptor());
}

EtsString *TypeAPIGetUndefinedTypeDescriptor()
{
    return EtsString::CreateFromMUtf8(TYPE_API_UNDEFINED_TYPE_DESC);
}

EtsInt TypeAPIGetClassAttributes(EtsClass *cls)
{
    if (UNLIKELY(cls == nullptr)) {
        ThrowNullPointerException();
        return 0;
    }
    uint32_t attrs = 0;
    attrs |= (cls->IsExtensible()) ? 0U : static_cast<uint32_t>(EtsTypeAPIAttributes::FINAL);

    return static_cast<EtsInt>(attrs);
}

// Features
EtsLong TypeAPIGetFieldsNum(EtsClass *cls)
{
    if (UNLIKELY(cls == nullptr)) {
        ThrowNullPointerException();
        return 0;
    }
    return cls->GetFieldsNumber();
}

EtsLong TypeAPIGetOwnFieldsNum(EtsClass *cls)
{
    if (UNLIKELY(cls == nullptr)) {
        ThrowNullPointerException();
        return 0;
    }
    return cls->GetOwnFieldsNumber();
}

static EtsTypeAPIField *CreateField(EtsField *field, EtsTypeAPIType *fieldType, EtsTypeAPIType *ownerType)
{
    ASSERT(field != nullptr);
    ASSERT(fieldType != nullptr);
    ASSERT(ownerType != nullptr);
    ASSERT(ownerType->GetRuntimeTypeDescriptor()->GetMutf8() == field->GetDeclaringClass()->GetDescriptor());

    auto *executionCtx = EtsExecutionContext::GetCurrent();
    [[maybe_unused]] EtsHandleScope scope(executionCtx);
    EtsHandle fieldTypeHandle(executionCtx, fieldType);
    EtsHandle ownerTypeHandle(executionCtx, ownerType);

    // Make the instance of Type API Field
    auto *apiField = EtsTypeAPIField::Create(executionCtx);
    if (UNLIKELY(apiField == nullptr)) {
        ThrowEtsException(executionCtx, PlatformTypes(executionCtx)->coreOutOfMemoryError, "field allocation failed");
        return nullptr;
    }
    EtsHandle<EtsTypeAPIField> typeapiField(executionCtx, apiField);
    ASSERT(typeapiField.GetPtr() != nullptr);

    // Set field's type, field's owner class type and name
    typeapiField->SetFieldType(fieldTypeHandle.GetPtr());
    typeapiField->SetOwnerType(ownerTypeHandle.GetPtr());
    auto name = ManglingUtils::GetDisplayNameStringFromField(field);
    typeapiField->SetName(name);

    // Set Access Modifier
    EtsTypeAPIAccessModifier accessMod;
    if (field->IsPublic()) {
        accessMod = EtsTypeAPIAccessModifier::PUBLIC;
    } else if (field->IsPrivate()) {
        accessMod = EtsTypeAPIAccessModifier::PRIVATE;
    } else {
        accessMod = EtsTypeAPIAccessModifier::PROTECTED;
    }
    typeapiField->SetAccessMod(accessMod);

    // Set specific attributes
    uint32_t attr = 0;
    attr |= (field->IsStatic()) ? static_cast<uint32_t>(EtsTypeAPIAttributes::STATIC) : 0U;
    attr |= (field->IsReadonly()) ? static_cast<uint32_t>(EtsTypeAPIAttributes::READONLY) : 0U;

    typeapiField->SetAttributes(attr);

    return typeapiField.GetPtr();
}

static ObjectHeader *GetFieldPtr(EtsField *field)
{
    if (field == nullptr) {
        return nullptr;
    }
    auto *executionCtx = EtsExecutionContext::GetCurrent();
    auto *box = EtsBoxPrimitive<EtsLong>::Create(executionCtx, reinterpret_cast<EtsLong>(field));
    if (UNLIKELY(box == nullptr)) {
        ThrowEtsException(executionCtx, PlatformTypes(executionCtx)->coreOutOfMemoryError,
                          "field pointer boxing failed");
        return nullptr;
    }
    return box->GetCoreType();
}

ObjectHeader *TypeAPIGetFieldPtr(EtsClass *cls, EtsLong idx)
{
    if (UNLIKELY(cls == nullptr)) {
        ThrowNullPointerException();
        return nullptr;
    }
    if (idx < 0 || idx >= cls->GetFieldsNumber()) {
        return nullptr;
    }
    EtsField *field = cls->GetFieldByIndex(idx);
    return GetFieldPtr(field);
}

ObjectHeader *TypeAPIGetOwnFieldPtr(EtsClass *cls, EtsLong idx)
{
    if (UNLIKELY(cls == nullptr)) {
        ThrowNullPointerException();
        return nullptr;
    }
    if (idx < 0 || idx >= cls->GetOwnFieldsNumber()) {
        return nullptr;
    }
    EtsField *field = cls->GetOwnFieldByIndex(idx);
    return GetFieldPtr(field);
}

static EtsField *GetField(EtsClass *cls, EtsString *name)
{
    PandaString fieldName;
    PandaVector<uint8_t> tree8Buf;
    PandaVector<uint16_t> tree16Buf;

    if (name->IsMUtf8()) {
        uint8_t *data = name->IsTreeString() ? name->GetTreeStringDataMUtf8(tree8Buf) : name->GetDataMUtf8();
        size_t len = name->GetUtf8Length();
        fieldName.resize(len);
        // NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-pointer-arithmetic)
        std::copy(data, data + len, fieldName.data());
    } else {
        uint16_t *data = name->IsTreeString() ? name->GetTreeStringDataUtf16(tree16Buf) : name->GetDataUtf16();
        size_t len = name->GetUtf8Length();
        fieldName.resize(len);
        ark::utf::ConvertRegionUtf16ToUtf8(data, reinterpret_cast<uint8_t *>(fieldName.data()), name->GetLength(), len,
                                           0, false);
    }

    auto instanceField = ManglingUtils::GetFieldIDByDisplayName(cls, fieldName);
    if (instanceField != nullptr) {
        return instanceField;
    }
    auto staticField = cls->GetStaticFieldIDByName(fieldName.c_str());
    if (staticField != nullptr) {
        return staticField;
    }
    return nullptr;
}

ObjectHeader *TypeAPIGetFieldPtrByName(EtsClass *cls, EtsString *name)
{
    if (UNLIKELY(cls == nullptr) || UNLIKELY(name == nullptr)) {
        ThrowNullPointerException();
        return nullptr;
    }
    auto *field = GetField(cls, name);
    return GetFieldPtr(field);
}

EtsString *TypeAPIGetFieldDescriptor(EtsLong fieldPtr)
{
    auto *field = reinterpret_cast<EtsField *>(fieldPtr);
    if (UNLIKELY(field == nullptr)) {
        ThrowNullPointerException();
        return nullptr;
    }
    return EtsString::CreateFromMUtf8(field->GetTypeDescriptor());
}

EtsClass *TypeAPIGetFieldOwner(EtsLong fieldPtr)
{
    auto *field = reinterpret_cast<EtsField *>(fieldPtr);
    if (UNLIKELY(field == nullptr)) {
        ThrowNullPointerException();
        return nullptr;
    }
    return field->GetDeclaringClass();
}

EtsTypeAPIField *TypeAPIGetField(EtsLong fieldPtr, EtsTypeAPIType *fieldType, EtsTypeAPIType *ownerType)
{
    auto *field = reinterpret_cast<EtsField *>(fieldPtr);
    if (UNLIKELY(field == nullptr) || UNLIKELY(fieldType == nullptr) || UNLIKELY(ownerType == nullptr)) {
        ThrowNullPointerException();
        return nullptr;
    }
    return CreateField(field, fieldType, ownerType);
}

EtsObject *TypeAPIGetStaticFieldValue(EtsTypeAPIType *ownerType, EtsString *name)
{
    auto *executionCtx = EtsExecutionContext::GetCurrent();
    if (UNLIKELY(ownerType == nullptr) || UNLIKELY(name == nullptr)) {
        ThrowNullPointerException();
        return nullptr;
    }
    auto fieldName = name->GetMutf8();
    auto *ownerCls = TypeAPIGetClass(ownerType->GetRuntimeTypeDescriptor(), ownerType->GetContextLinker());
    if (UNLIKELY(ownerCls == nullptr)) {
        ThrowEtsException(executionCtx, PlatformTypes(executionCtx)->coreTypeError, "owner class is not found");
        return nullptr;
    }
    auto *field = ownerCls->GetStaticFieldIDByName(fieldName.c_str());
    if (UNLIKELY(field == nullptr || !field->IsStatic())) {
        ThrowEtsException(executionCtx, PlatformTypes(executionCtx)->coreTypeError, "static field is not found");
        return nullptr;
    }

    if (field->GetType()->IsPrimitive()) {
        return EtsPrimitiveTypeEnumToComptimeConstant(
            // CC-OFFNXT(G.FMT.14-CPP) project code style
            ConvertPandaTypeToEtsType(field->GetCoreType()->GetType()), [&](auto type) -> EtsObject * {
                using T = EtsTypeEnumToCppType<decltype(type)::value>;
                auto val = ownerCls->GetRuntimeClass()->GetFieldPrimitive<T>(*field->GetCoreType());
                // SUPPRESS_CSA_NEXTLINE(alpha.core.WasteObjHeader)
                return EtsBoxPrimitive<T>::Create(EtsExecutionContext::GetCurrent(), val);
            });
    }

    return EtsObject::FromCoreType(ownerCls->GetRuntimeClass()->GetFieldObject(*field->GetCoreType()));
}

void TypeAPISetStaticFieldValue(EtsTypeAPIType *ownerType, EtsString *name, EtsObject *v)
{
    auto executionCtx = EtsExecutionContext::GetCurrent();
    if (UNLIKELY(ownerType == nullptr) || UNLIKELY(name == nullptr)) {
        ThrowNullPointerException();
        return;
    }
    [[maybe_unused]] EtsHandleScope scope(executionCtx);
    EtsHandle valuePtr(executionCtx, v);
    auto fieldName = name->GetMutf8();

    auto *ownerCls = TypeAPIGetClass(ownerType->GetRuntimeTypeDescriptor(), ownerType->GetContextLinker());
    if (UNLIKELY(ownerCls == nullptr)) {
        ThrowEtsException(executionCtx, PlatformTypes(executionCtx)->coreTypeError, "owner class is not found");
        return;
    }
    auto *field = ownerCls->GetStaticFieldIDByName(fieldName.c_str());
    if (UNLIKELY(field == nullptr || !field->IsStatic())) {
        ThrowEtsException(executionCtx, PlatformTypes(executionCtx)->coreTypeError, "static field is not found");
        return;
    }

    if (field->GetType()->IsPrimitive()) {
        EtsPrimitiveTypeEnumToComptimeConstant(
            ConvertPandaTypeToEtsType(field->GetCoreType()->GetType()), [&](auto type) {
                using T = EtsTypeEnumToCppType<decltype(type)::value>;
                // SUPPRESS_CSA_NEXTLINE(alpha.core.WasteObjHeader)
                ownerCls->GetRuntimeClass()->SetFieldPrimitive<T>(
                    *field->GetCoreType(), EtsBoxPrimitive<T>::FromCoreType(valuePtr.GetPtr())->GetValue());
            });
    } else {
        ownerCls->GetRuntimeClass()->SetFieldObject(*field->GetCoreType(), valuePtr->GetCoreType());
    }
}

EtsLong TypeAPIGetMethodsNum(EtsClass *cls)
{
    if (UNLIKELY(cls == nullptr)) {
        ThrowNullPointerException();
        return 0;
    }
    return cls->GetMethodsNum();
}

EtsLong TypeAPIGetConstructorsNum(EtsClass *cls)
{
    if (UNLIKELY(cls == nullptr)) {
        ThrowNullPointerException();
        return 0;
    }
    auto methods = cls->GetConstructors();
    return methods.size();
}

EtsString *TypeAPIGetMethodDescriptor(EtsClass *cls, EtsLong i)
{
    if (UNLIKELY(cls == nullptr)) {
        ThrowNullPointerException();
        return nullptr;
    }
    if (0 <= i && i < static_cast<EtsLong>(cls->GetMethodsNum())) {
        auto desc = cls->GetMethodByIndex(i)->GetDescriptor();
        return EtsString::CreateFromMUtf8(desc.c_str());
    }
    return nullptr;
}

EtsString *TypeAPIGetConstructorDescriptor(EtsClass *cls, EtsLong i)
{
    if (UNLIKELY(cls == nullptr)) {
        ThrowNullPointerException();
        return nullptr;
    }
    auto constructors = cls->GetConstructors();
    if (0 <= i && i < static_cast<EtsLong>(constructors.size())) {
        auto desc = constructors[i]->GetDescriptor();
        return EtsString::CreateFromMUtf8(desc.c_str());
    }
    return nullptr;
}

/**
 * @brief Compute the EtsTypeAPIAttributes bitmask for a method from its reflection flags.
 *
 * Encodes STATIC/CONSTRUCTOR/ABSTRACT/GETTER/SETTER/FINAL, plus NATIVE/ASYNC (async annotation
 * wins over native, mirroring the original inline logic).
 */
static uint32_t ComputeMethodAttributes(EtsMethod *method)
{
    uint32_t attr = 0;
    attr |= (method->IsStatic()) ? static_cast<uint32_t>(EtsTypeAPIAttributes::STATIC) : 0U;
    attr |= (method->IsConstructor()) ? static_cast<uint32_t>(EtsTypeAPIAttributes::CONSTRUCTOR) : 0U;
    attr |= (method->IsAbstract()) ? static_cast<uint32_t>(EtsTypeAPIAttributes::ABSTRACT) : 0U;
    attr |= (method->IsGetter()) ? static_cast<uint32_t>(EtsTypeAPIAttributes::GETTER) : 0U;
    attr |= (method->IsSetter()) ? static_cast<uint32_t>(EtsTypeAPIAttributes::SETTER) : 0U;
    attr |= (method->IsFinal()) ? static_cast<uint32_t>(EtsTypeAPIAttributes::FINAL) : 0U;
    panda_file::File::EntityId asyncAnnId = EtsAnnotation::FindAsyncAnnotation(method->GetPandaMethod());
    attr |= (method->IsNative() && !asyncAnnId.IsValid()) ? static_cast<uint32_t>(EtsTypeAPIAttributes::NATIVE) : 0U;
    attr |= (asyncAnnId.IsValid()) ? static_cast<uint32_t>(EtsTypeAPIAttributes::ASYNC) : 0U;
    return attr;
}

/**
 * @brief Resolve a method's display name for TypeAPI ("constructor" for instance constructors, else the
 *        method name). Returns nullptr on OOM (pending exception already set).
 */
static EtsString *ResolveMethodName(EtsMethod *method)
{
    EtsString *name;
    if (method->IsInstanceConstructor()) {
        name = EtsString::CreateFromMUtf8(CONSTRUCTOR_NAME);
    } else {
        name = method->GetNameString();
    }
    if (UNLIKELY(name == nullptr)) {
        auto *executionCtx = EtsExecutionContext::GetCurrent();
        ThrowEtsException(executionCtx, PlatformTypes(executionCtx)->coreOutOfMemoryError,
                          "method name allocation failed");
        return nullptr;
    }
    return name;
}

static EtsTypeAPIMethod *CreateMethodUnderHandleScope(EtsHandle<EtsTypeAPIType> &methodTypeHandle, EtsMethod *method,
                                                      EtsHandle<EtsTypeAPIType> &ownerTypeHandle)
{
    ASSERT(methodTypeHandle.GetPtr() != nullptr);
    ASSERT(ownerTypeHandle.GetPtr() != nullptr);
    if (UNLIKELY(method == nullptr)) {
        ThrowNullPointerException();
        return nullptr;
    }

    auto *executionCtx = EtsExecutionContext::GetCurrent();
    ASSERT(executionCtx != nullptr);
    auto *apiMethod = EtsTypeAPIMethod::Create(executionCtx);
    if (UNLIKELY(apiMethod == nullptr)) {
        ThrowEtsException(executionCtx, PlatformTypes(executionCtx)->coreOutOfMemoryError, "method allocation failed");
        return nullptr;
    }
    EtsHandle<EtsTypeAPIMethod> typeapiMethod(executionCtx, apiMethod);
    ASSERT(typeapiMethod.GetPtr() != nullptr);

    // Set Type
    typeapiMethod->SetMethodType(methodTypeHandle.GetPtr());
    typeapiMethod->SetOwnerType(ownerTypeHandle.GetPtr());
    EtsString *name = ResolveMethodName(method);
    if (UNLIKELY(name == nullptr)) {
        return nullptr;
    }
    typeapiMethod.GetPtr()->SetName(name);

    // Set Access Modifier
    EtsTypeAPIAccessModifier accessMod;
    if (method->IsPublic()) {
        accessMod = EtsTypeAPIAccessModifier::PUBLIC;
    } else if (method->IsPrivate()) {
        accessMod = EtsTypeAPIAccessModifier::PRIVATE;
    } else {
        accessMod = EtsTypeAPIAccessModifier::PROTECTED;
    }
    typeapiMethod.GetPtr()->SetAccessMod(accessMod);

    // Set specific attributes
    typeapiMethod.GetPtr()->SetAttributes(ComputeMethodAttributes(method));
    return typeapiMethod.GetPtr();
}

static EtsMethod *GetEtsMethod(EtsTypeAPIType *methodType)
{
    if (UNLIKELY(methodType == nullptr)) {
        ThrowNullPointerException();
        return nullptr;
    }
    auto desc = methodType->GetRuntimeTypeDescriptor()->GetMutf8();
    return EtsMethod::FromTypeDescriptor(desc, methodType->GetContextLinker());
}

EtsTypeAPIMethod *TypeAPIGetMethod(ObjectHeader *methodTypeObj, EtsTypeAPIType *ownerType)
{
    auto *executionCtx = EtsExecutionContext::GetCurrent();
    if (UNLIKELY(methodTypeObj == nullptr) || UNLIKELY(ownerType == nullptr)) {
        ThrowNullPointerException();
        return nullptr;
    }
    [[maybe_unused]] EtsHandleScope scope(executionCtx);
    EtsHandle<EtsTypeAPIType> methodTypeHandle(executionCtx, EtsTypeAPIType::FromCoreType(methodTypeObj));
    EtsHandle ownerTypeHandle(executionCtx, ownerType);

    auto *method = GetEtsMethod(methodTypeHandle.GetPtr());
    if (UNLIKELY(method == nullptr)) {
        return nullptr;
    }
    ASSERT(method->GetClass() != nullptr);
    ASSERT(ownerTypeHandle.GetPtr() != nullptr);
    ASSERT(ownerTypeHandle.GetPtr()->GetRuntimeTypeDescriptor() != nullptr);
    ASSERT(ownerTypeHandle.GetPtr()->GetRuntimeTypeDescriptor()->GetMutf8() == method->GetClass()->GetDescriptor());
    return CreateMethodUnderHandleScope(methodTypeHandle, method, ownerTypeHandle);
}

EtsLong TypeAPIGetInterfacesNum(EtsClass *cls)
{
    if (UNLIKELY(cls == nullptr)) {
        ThrowNullPointerException();
        return 0;
    }
    return cls->GetRuntimeClass()->GetInterfaces().size();
}

EtsClass *TypeAPIGetInterface(EtsClass *cls, EtsLong i)
{
    if (UNLIKELY(cls == nullptr)) {
        ThrowNullPointerException();
        return nullptr;
    }
    auto interfaces = cls->GetRuntimeClass()->GetInterfaces();
    if (0 <= i && i < static_cast<EtsLong>(interfaces.size())) {
        return EtsClass::FromRuntimeClass(interfaces[i]);
    }
    return nullptr;
}

EtsInt TypeAPIGetFunctionAttributes([[maybe_unused]] EtsString *td)
{
    // NOTE(shumilov-petr): Not implemented
    return 0;
}

EtsString *TypeAPIGetArrayElementType(EtsClass *cls)
{
    if (UNLIKELY(cls == nullptr)) {
        ThrowNullPointerException();
        return nullptr;
    }
    auto *executionCtx = EtsExecutionContext::GetCurrent();
    if (UNLIKELY(!cls->IsArrayClass())) {
        ThrowEtsException(executionCtx, PlatformTypes(executionCtx)->coreTypeError, "class is not an array class");
        return nullptr;
    }
    auto *componentClass = cls->GetComponentType();
    if (UNLIKELY(componentClass == nullptr)) {
        ThrowEtsException(executionCtx, PlatformTypes(executionCtx)->coreTypeError,
                          "array component type is not found");
        return nullptr;
    }
    return EtsString::CreateFromMUtf8(componentClass->GetDescriptor());
}

static EtsObject *MakeObjectsArray(EtsString *elemTd, EtsRuntimeLinker *contextLinker, EtsLong len)
{
    if (UNLIKELY(elemTd == nullptr)) {
        ThrowNullPointerException();
        return nullptr;
    }
    auto *executionCtx = EtsExecutionContext::GetCurrent();
    if (UNLIKELY(len < 0 || len > static_cast<EtsLong>(UINT32_MAX))) {
        ThrowEtsException(executionCtx, PlatformTypes(executionCtx)->coreRangeError, "array length is out of bounds");
        return nullptr;
    }
    [[maybe_unused]] EtsHandleScope scope(executionCtx);

    auto *elementClass = TypeAPIGetClass(elemTd, contextLinker);
    if (UNLIKELY(elementClass == nullptr)) {
        ThrowEtsException(executionCtx, PlatformTypes(executionCtx)->coreTypeError, "element class is not found");
        return nullptr;
    }
    auto *array = EtsObjectArray::Create(elementClass, static_cast<uint32_t>(len));
    if (UNLIKELY(array == nullptr)) {
        ThrowEtsException(executionCtx, PlatformTypes(executionCtx)->coreOutOfMemoryError, "array allocation failed");
        return nullptr;
    }
    EtsHandle arrayHandle(executionCtx, array);
    for (EtsLong i = 0; i < len; ++i) {
        auto *element = elementClass->CreateInstance();
        if (element == nullptr) {
            ASSERT(executionCtx->GetMT()->HasPendingException());
            return nullptr;
        }
        arrayHandle->Set(static_cast<uint32_t>(i), element);
    }
    return arrayHandle->AsObject();
}

EtsObject *TypeAPIMakeArrayInstance(EtsString *td, EtsRuntimeLinker *contextLinker, EtsLong len)
{
    if (UNLIKELY(td == nullptr)) {
        ThrowNullPointerException();
        return nullptr;
    }
    auto *executionCtx = EtsExecutionContext::GetCurrent();
    if (UNLIKELY(len < 0 || len > static_cast<EtsLong>(UINT32_MAX))) {
        ThrowEtsException(executionCtx, PlatformTypes(executionCtx)->coreRangeError, "array length is out of bounds");
        return nullptr;
    }
    // G.FMT.14-CPP requires the `*` attached to the type; clang-format would force a floating `*`
    // in this trailing-return-type position, so suppress formatting for this lambda.
    // clang-format off
    auto alloc = [executionCtx](auto *arr) -> EtsObject* {
        if (UNLIKELY(arr == nullptr)) {
            ThrowEtsException(executionCtx, PlatformTypes(executionCtx)->coreOutOfMemoryError,
                              "array allocation failed");
            return nullptr;
        }
        return arr->AsObject();
    };
    // clang-format on
    auto typeDesc = td->GetMutf8();
    // This check is always done before intrinsic is called
    ASSERT(!typeDesc.empty());
    auto valType = ark::panda_file::Type::GetTypeIdBySignature(typeDesc[0]);
    switch (valType.GetId()) {
        case panda_file::Type::TypeId::U1:
            return alloc(EtsBooleanArray::Create(static_cast<uint32_t>(len)));
        case panda_file::Type::TypeId::I8:
            return alloc(EtsByteArray::Create(static_cast<uint32_t>(len)));
        case panda_file::Type::TypeId::U16:
            return alloc(EtsCharArray::Create(static_cast<uint32_t>(len)));
        case panda_file::Type::TypeId::I16:
            return alloc(EtsShortArray::Create(static_cast<uint32_t>(len)));
        case panda_file::Type::TypeId::I32:
            return alloc(EtsIntArray::Create(static_cast<uint32_t>(len)));
        case panda_file::Type::TypeId::I64:
            return alloc(EtsLongArray::Create(static_cast<uint32_t>(len)));
        case panda_file::Type::TypeId::F32:
            return alloc(EtsFloatArray::Create(static_cast<uint32_t>(len)));
        case panda_file::Type::TypeId::F64:
            return alloc(EtsDoubleArray::Create(static_cast<uint32_t>(len)));
        case panda_file::Type::TypeId::REFERENCE:
            return MakeObjectsArray(td, contextLinker, len);
        default:
            UNREACHABLE();
    }
}

EtsBoolean TypeAPIIsInheritedFrom(EtsClass *lhs, EtsClass *rhs)
{
    if (UNLIKELY(lhs == nullptr) || UNLIKELY(rhs == nullptr)) {
        ThrowNullPointerException();
        return 0;
    }
    return static_cast<EtsBoolean>(lhs->GetRuntimeClass()->Implements(rhs->GetRuntimeClass()));
}

EtsLong TypeAPIGetParametersNum(ObjectHeader *functionType)
{
    if (UNLIKELY(functionType == nullptr)) {
        ThrowNullPointerException();
        return 0;
    }
    auto *function = GetEtsMethod(EtsTypeAPIType::FromCoreType(functionType));
    if (UNLIKELY(function == nullptr)) {
        return 0;
    }
    return function->GetParametersNum();
}

EtsString *TypeAPIGetParameterDescriptor(ObjectHeader *functionType, EtsLong i)
{
    if (UNLIKELY(functionType == nullptr)) {
        ThrowNullPointerException();
        return nullptr;
    }
    auto *function = GetEtsMethod(EtsTypeAPIType::FromCoreType(functionType));
    if (UNLIKELY(function == nullptr)) {
        return nullptr;
    }

    if (i < 0 || i >= function->GetParametersNum()) {
        return nullptr;
    }
    // 0 is recevier type
    i = function->IsStatic() ? i : i + 1;
    const auto *argType = function->ResolveArgType(i);
    if (UNLIKELY(argType == nullptr)) {
        auto *executionCtx = EtsExecutionContext::GetCurrent();
        ThrowEtsException(executionCtx, PlatformTypes(executionCtx)->coreTypeError, "parameter type is not resolved");
        return nullptr;
    }
    const auto *desc = argType->GetDescriptor();
    return EtsString::CreateFromMUtf8(desc);
}

static EtsTypeAPIParameter *CreateParameterUnderHandleScope(EtsHandle<EtsTypeAPIType> &paramTypeHandle,
                                                            EtsMethod *function, EtsLong i)
{
    ASSERT(paramTypeHandle.GetPtr() != nullptr);

    auto *executionCtx = EtsExecutionContext::GetCurrent();
    auto *param = EtsTypeAPIParameter::Create(executionCtx);
    if (UNLIKELY(param == nullptr)) {
        ThrowEtsException(executionCtx, PlatformTypes(executionCtx)->coreOutOfMemoryError,
                          "parameter allocation failed");
        return nullptr;
    }
    EtsHandle<EtsTypeAPIParameter> typeapiParameter(executionCtx, param);

    // Set parameter's Type
    typeapiParameter->SetParameterType(paramTypeHandle.GetPtr());

    // NOTE(shumilov-petr): It's a temporary solution, extra type info dumping required
    auto name = std::to_string(i);
    auto *pname = EtsString::CreateFromUtf8(name.data(), name.size());
    if (UNLIKELY(pname == nullptr)) {
        ThrowEtsException(executionCtx, PlatformTypes(executionCtx)->coreOutOfMemoryError,
                          "parameter name allocation failed");
        return nullptr;
    }
    EtsHandle<EtsString> pnameHandle(executionCtx, pname);
    typeapiParameter.GetPtr()->SetName(pnameHandle.GetPtr());

    // Set specific attributes
    uint32_t attr = 0U;
    auto hasRestParam = function->HasRestParam();
    auto isRestParam = (i == (function->GetNumArgs() - 1));
    if (hasRestParam && isRestParam) {
        attr |= static_cast<uint32_t>(EtsTypeAPIAttributes::REST);
    } else {
        // rest param can not be optional
        auto minArgCountOpt = function->TryGetMinArgCount();
        attr |= minArgCountOpt.has_value() && (i > minArgCountOpt.value())
                    ? static_cast<uint32_t>(EtsTypeAPIAttributes::OPTIONAL)
                    : 0U;
    }
    typeapiParameter.GetPtr()->SetAttributes(attr);
    return typeapiParameter.GetPtr();
}

EtsTypeAPIParameter *TypeAPIGetParameter(ObjectHeader *functionType, EtsLong i, EtsTypeAPIType *paramType)
{
    auto *executionCtx = EtsExecutionContext::GetCurrent();
    if (UNLIKELY(functionType == nullptr) || UNLIKELY(paramType == nullptr)) {
        ThrowNullPointerException();
        return nullptr;
    }
    [[maybe_unused]] EtsHandleScope scope(executionCtx);
    EtsHandle<EtsTypeAPIType> paramTypeHandle(executionCtx, paramType);

    // The resolved `function` might be used for attributes resolution in future implementation
    auto *function = GetEtsMethod(EtsTypeAPIType::FromCoreType(functionType));
    if (UNLIKELY(function == nullptr)) {
        return nullptr;
    }
    if (UNLIKELY(i < 0 || i >= function->GetNumArgs())) {
        ThrowEtsException(executionCtx, PlatformTypes(executionCtx)->coreRangeError,
                          "parameter index is out of bounds");
        return nullptr;
    }
    // 0 is recevier type
    i = function->IsStatic() ? i : i + 1;
    return CreateParameterUnderHandleScope(paramTypeHandle, function, i);
}

EtsString *TypeAPIGetResultTypeDescriptor(ObjectHeader *functionType)
{
    if (UNLIKELY(functionType == nullptr)) {
        ThrowNullPointerException();
        return nullptr;
    }
    auto *function = GetEtsMethod(EtsTypeAPIType::FromCoreType(functionType));
    if (UNLIKELY(function == nullptr)) {
        return nullptr;
    }
    const auto *type = function->GetReturnTypeDescriptor().data();
    return EtsString::CreateFromMUtf8(type);
}

EtsString *TypeAPIGetReceiverTypeDescriptor(ObjectHeader *functionType)
{
    if (UNLIKELY(functionType == nullptr)) {
        ThrowNullPointerException();
        return nullptr;
    }
    auto *function = GetEtsMethod(EtsTypeAPIType::FromCoreType(functionType));
    if (UNLIKELY(function == nullptr)) {
        return nullptr;
    }
    if (function->IsStatic()) {
        return nullptr;
    }
    auto type = function->ResolveArgType(0);
    if (UNLIKELY(type == nullptr)) {
        auto *executionCtx = EtsExecutionContext::GetCurrent();
        ThrowEtsException(executionCtx, PlatformTypes(executionCtx)->coreTypeError, "receiver type is not resolved");
        return nullptr;
    }
    return EtsString::CreateFromMUtf8(type->GetDescriptor());
}

EtsClass *TypeAPIGetDeclaringClassImpl(EtsTypeAPIType *type)
{
    auto *method = GetEtsMethod(type);
    return (method != nullptr) ? method->GetClass() : nullptr;
}

EtsString *TypeAPIGetFunctionObjectNameFromAnnotation(EtsObject *functionObj)
{
    if (UNLIKELY(functionObj == nullptr)) {
        ThrowNullPointerException();
        return nullptr;
    }
    static constexpr std::string_view ANNO_NAME = "Lstd/core/NamedFunctionObject;";

    auto *executionCtx = EtsExecutionContext::GetCurrent();
    [[maybe_unused]] EtsHandleScope scope(executionCtx);

    auto *etsClass = functionObj->GetClass();
    auto *runtimeClass = etsClass->GetRuntimeClass();
    const panda_file::File &pf = *runtimeClass->GetPandaFile();
    panda_file::ClassDataAccessor cda(pf, runtimeClass->GetFileId());
    EtsHandle<EtsString> retStrHandle;
    cda.EnumerateAnnotations([&pf, &retStrHandle, &executionCtx](panda_file::File::EntityId annId) {
        panda_file::AnnotationDataAccessor ada(pf, annId);
        const char *className = utf::Mutf8AsCString(pf.GetStringData(ada.GetClassId()).data);
        if (className == ANNO_NAME) {
            const auto value = ada.GetElement(0).GetScalarValue();
            const auto id = value.Get<panda_file::File::EntityId>();
            auto stringData = pf.GetStringData(id);
            retStrHandle = EtsHandle<EtsString>(
                executionCtx, EtsString::CreateFromMUtf8(reinterpret_cast<const char *>(stringData.data)));
        }
    });

    if (retStrHandle.GetPtr() == nullptr) {
        auto *emptyString = EtsString::CreateNewEmptyString();
        if (UNLIKELY(emptyString == nullptr)) {
            ThrowEtsException(executionCtx, PlatformTypes(executionCtx)->coreOutOfMemoryError,
                              "empty string allocation failed");
            return nullptr;
        }
        retStrHandle = EtsHandle<EtsString>(executionCtx, emptyString);
    }

    return retStrHandle.GetPtr();
}

}  // namespace ark::ets::intrinsics
