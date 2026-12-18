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

#include "ets_vm.h"
#include "intrinsics.h"
#include "mem/vm_handle.h"
#include "plugins/ets/runtime/ets_exceptions.h"
#include "plugins/ets/runtime/ets_platform_types.h"
#include "plugins/ets/runtime/types/ets_object.h"
#include "plugins/ets/runtime/types/ets_string.h"
#include "plugins/ets/runtime/types/ets_box_primitive-inl.h"
#include "plugins/ets/runtime/ets_panda_file_items.h"
#include "plugins/ets/runtime/ets_utils.h"
#include "types/ets_array.h"
#include "types/ets_box_primitive.h"
#include "types/ets_class.h"
#include "types/ets_method.h"
#include "types/ets_primitives.h"
#include "types/ets_type.h"
#include "types/ets_type_comptime_traits.h"
#include "types/ets_typeapi.h"
#include "types/ets_typeapi_field.h"

namespace ark::ets::intrinsics {

void ValueAPISetFieldObject(EtsObject *obj, EtsLong i, EtsObject *val)
{
    if (UNLIKELY(obj == nullptr)) {
        ThrowNullPointerException();
        return;
    }
    auto executionCtx = EtsExecutionContext::GetCurrent();
    [[maybe_unused]] EtsHandleScope scope(executionCtx);
    EtsHandle<EtsObject> objHandle(executionCtx, obj);
    EtsHandle<EtsObject> valHandle(executionCtx, val);
    auto typeClass = objHandle->GetClass();
    auto fieldObject = typeClass->GetFieldByIndex(i);
    if (UNLIKELY(fieldObject == nullptr)) {
        ThrowEtsException(executionCtx, PlatformTypes(executionCtx)->coreRangeError, "field index is out of bounds");
        return;
    }
    objHandle->SetFieldObject(fieldObject, valHandle.GetPtr());
}

template <typename T>
void SetFieldValue(EtsObject *obj, EtsLong i, T val)
{
    if (UNLIKELY(obj == nullptr)) {
        ThrowNullPointerException();
        return;
    }
    auto executionCtx = EtsExecutionContext::GetCurrent();
    [[maybe_unused]] EtsHandleScope scope(executionCtx);
    EtsHandle<EtsObject> objHandle(executionCtx, obj);
    auto typeClass = objHandle->GetClass();
    auto fieldObject = typeClass->GetFieldByIndex(i);
    if (UNLIKELY(fieldObject == nullptr)) {
        ThrowEtsException(executionCtx, PlatformTypes(executionCtx)->coreRangeError, "field index is out of bounds");
        return;
    }
    if (fieldObject->GetType()->IsBoxed()) {
        auto *boxedVal = EtsBoxPrimitive<T>::Create(executionCtx, val);
        objHandle->SetFieldObject(fieldObject, boxedVal);
        return;
    }
    objHandle->SetFieldPrimitive<T>(fieldObject, val);
}

void ValueAPISetFieldBoolean(EtsObject *obj, EtsLong i, EtsBoolean val)
{
    SetFieldValue(obj, i, val);
}

void ValueAPISetFieldByte(EtsObject *obj, EtsLong i, EtsByte val)
{
    SetFieldValue(obj, i, val);
}

void ValueAPISetFieldShort(EtsObject *obj, EtsLong i, EtsShort val)
{
    SetFieldValue(obj, i, val);
}

void ValueAPISetFieldChar(EtsObject *obj, EtsLong i, EtsChar val)
{
    SetFieldValue(obj, i, val);
}

void ValueAPISetFieldInt(EtsObject *obj, EtsLong i, EtsInt val)
{
    SetFieldValue(obj, i, val);
}

void ValueAPISetFieldLong(EtsObject *obj, EtsLong i, EtsLong val)
{
    SetFieldValue(obj, i, val);
}

void ValueAPISetFieldFloat(EtsObject *obj, EtsLong i, EtsFloat val)
{
    SetFieldValue(obj, i, val);
}

void ValueAPISetFieldDouble(EtsObject *obj, EtsLong i, EtsDouble val)
{
    SetFieldValue(obj, i, val);
}

void ValueAPISetFieldByNameObject(EtsObject *obj, EtsString *name, EtsObject *val)
{
    if (UNLIKELY(obj == nullptr) || UNLIKELY(name == nullptr)) {
        ThrowNullPointerException();
        return;
    }
    auto executionCtx = EtsExecutionContext::GetCurrent();
    [[maybe_unused]] EtsHandleScope scope(executionCtx);
    EtsHandle<EtsObject> objHandle(executionCtx, obj);
    EtsHandle<EtsString> nameHandle(executionCtx, name);
    EtsHandle<EtsObject> valHandle(executionCtx, val);
    auto typeClass = objHandle->GetClass();
    auto fieldObject = ManglingUtils::GetFieldIDByDisplayName(typeClass, nameHandle->GetMutf8());
    if (UNLIKELY(fieldObject == nullptr)) {
        ThrowEtsException(executionCtx, PlatformTypes(executionCtx)->coreTypeError, "field is not found by name");
        return;
    }
    objHandle->SetFieldObject(fieldObject, valHandle.GetPtr());
}

template <typename T>
void SetFieldByNameValue(EtsObject *obj, EtsString *name, T val)
{
    if (UNLIKELY(obj == nullptr) || UNLIKELY(name == nullptr)) {
        ThrowNullPointerException();
        return;
    }
    auto executionCtx = EtsExecutionContext::GetCurrent();
    [[maybe_unused]] EtsHandleScope scope(executionCtx);
    EtsHandle<EtsObject> objHandle(executionCtx, obj);
    EtsHandle<EtsString> nameHandle(executionCtx, name);
    auto typeClass = objHandle->GetClass();
    auto fieldObject = ManglingUtils::GetFieldIDByDisplayName(typeClass, nameHandle->GetMutf8());
    if (UNLIKELY(fieldObject == nullptr)) {
        ThrowEtsException(executionCtx, PlatformTypes(executionCtx)->coreTypeError, "field is not found by name");
        return;
    }
    if (fieldObject->GetType()->IsBoxed()) {
        auto *boxedVal = EtsBoxPrimitive<T>::Create(executionCtx, val);
        objHandle->SetFieldObject(fieldObject, boxedVal);
        return;
    }
    objHandle->SetFieldPrimitive<T>(fieldObject, val);
}

void ValueAPISetFieldByNameBoolean(EtsObject *obj, EtsString *name, EtsBoolean val)
{
    SetFieldByNameValue(obj, name, val);
}

void ValueAPISetFieldByNameByte(EtsObject *obj, EtsString *name, EtsByte val)
{
    SetFieldByNameValue(obj, name, val);
}

void ValueAPISetFieldByNameShort(EtsObject *obj, EtsString *name, EtsShort val)
{
    SetFieldByNameValue(obj, name, val);
}

void ValueAPISetFieldByNameChar(EtsObject *obj, EtsString *name, EtsChar val)
{
    SetFieldByNameValue(obj, name, val);
}

void ValueAPISetFieldByNameInt(EtsObject *obj, EtsString *name, EtsInt val)
{
    SetFieldByNameValue(obj, name, val);
}

void ValueAPISetFieldByNameLong(EtsObject *obj, EtsString *name, EtsLong val)
{
    SetFieldByNameValue(obj, name, val);
}

void ValueAPISetFieldByNameFloat(EtsObject *obj, EtsString *name, EtsFloat val)
{
    SetFieldByNameValue(obj, name, val);
}

void ValueAPISetFieldByNameDouble(EtsObject *obj, EtsString *name, EtsDouble val)
{
    SetFieldByNameValue(obj, name, val);
}

EtsObject *ValueAPIGetFieldObject(EtsObject *obj, EtsLong i)
{
    if (UNLIKELY(obj == nullptr)) {
        ThrowNullPointerException();
        return nullptr;
    }
    auto fieldObject = obj->GetClass()->GetFieldByIndex(i);
    if (UNLIKELY(fieldObject == nullptr)) {
        auto *executionCtx = EtsExecutionContext::GetCurrent();
        ThrowEtsException(executionCtx, PlatformTypes(executionCtx)->coreRangeError, "field index is out of bounds");
        return nullptr;
    }
    return obj->GetFieldObject(fieldObject);
}

template <typename T>
T GetFieldValue(EtsObject *obj, EtsLong i)
{
    if (UNLIKELY(obj == nullptr)) {
        ThrowNullPointerException();
        return T {};
    }
    auto executionCtx = EtsExecutionContext::GetCurrent();
    [[maybe_unused]] EtsHandleScope scope(executionCtx);
    EtsHandle<EtsObject> objHandle(executionCtx, obj);
    auto typeClass = objHandle->GetClass();
    auto fieldObject = typeClass->GetFieldByIndex(i);
    if (UNLIKELY(fieldObject == nullptr)) {
        ThrowEtsException(executionCtx, PlatformTypes(executionCtx)->coreRangeError, "field index is out of bounds");
        return T {};
    }
    if (fieldObject->GetType()->IsBoxed()) {
        auto *boxedObj = objHandle->GetFieldObject(fieldObject);
        if (UNLIKELY(boxedObj == nullptr)) {
            ThrowEtsException(executionCtx, PlatformTypes(executionCtx)->coreTypeError, "boxed field value is null");
            return T {};
        }
        return EtsBoxPrimitive<T>::FromCoreType(boxedObj)->GetValue();
    }
    return objHandle->GetFieldPrimitive<T>(fieldObject);
}

EtsBoolean ValueAPIGetFieldBoolean(EtsObject *obj, EtsLong i)
{
    return GetFieldValue<EtsBoolean>(obj, i);
}

EtsByte ValueAPIGetFieldByte(EtsObject *obj, EtsLong i)
{
    return GetFieldValue<EtsByte>(obj, i);
}

EtsShort ValueAPIGetFieldShort(EtsObject *obj, EtsLong i)
{
    return GetFieldValue<EtsShort>(obj, i);
}

EtsChar ValueAPIGetFieldChar(EtsObject *obj, EtsLong i)
{
    return GetFieldValue<EtsChar>(obj, i);
}

EtsInt ValueAPIGetFieldInt(EtsObject *obj, EtsLong i)
{
    return GetFieldValue<EtsInt>(obj, i);
}

EtsLong ValueAPIGetFieldLong(EtsObject *obj, EtsLong i)
{
    return GetFieldValue<EtsLong>(obj, i);
}

EtsFloat ValueAPIGetFieldFloat(EtsObject *obj, EtsLong i)
{
    return GetFieldValue<EtsFloat>(obj, i);
}

EtsDouble ValueAPIGetFieldDouble(EtsObject *obj, EtsLong i)
{
    return GetFieldValue<EtsDouble>(obj, i);
}

EtsObject *ValueAPIGetFieldByNameObject(EtsObject *obj, EtsString *name)
{
    auto executionCtx = EtsExecutionContext::GetCurrent();
    if (UNLIKELY(obj == nullptr) || UNLIKELY(name == nullptr)) {
        ThrowNullPointerException();
        return nullptr;
    }
    [[maybe_unused]] EtsHandleScope scope(executionCtx);
    EtsHandle<EtsObject> objHandle(executionCtx, obj);
    auto typeClass = objHandle->GetClass();
    auto fieldObject = ManglingUtils::GetFieldIDByDisplayName(typeClass, name->GetMutf8());
    if (UNLIKELY(fieldObject == nullptr)) {
        ThrowEtsException(executionCtx, PlatformTypes(executionCtx)->coreTypeError, "field is not found by name");
        return nullptr;
    }
    return objHandle->GetFieldObject(fieldObject);
}

template <typename T>
T GetFieldByNameValue(EtsObject *obj, EtsString *name)
{
    auto executionCtx = EtsExecutionContext::GetCurrent();
    if (UNLIKELY(obj == nullptr) || UNLIKELY(name == nullptr)) {
        ThrowNullPointerException();
        return T {};
    }
    [[maybe_unused]] EtsHandleScope scope(executionCtx);
    EtsHandle<EtsObject> objHandle(executionCtx, obj);
    auto typeClass = objHandle->GetClass();
    auto fieldObject = ManglingUtils::GetFieldIDByDisplayName(typeClass, name->GetMutf8());
    if (UNLIKELY(fieldObject == nullptr)) {
        ThrowEtsException(executionCtx, PlatformTypes(executionCtx)->coreTypeError, "field is not found by name");
        return T {};
    }
    if (fieldObject->GetType()->IsBoxed()) {
        auto *boxedObj = objHandle->GetFieldObject(fieldObject);
        if (UNLIKELY(boxedObj == nullptr)) {
            ThrowEtsException(executionCtx, PlatformTypes(executionCtx)->coreTypeError, "boxed field value is null");
            return T {};
        }
        return EtsBoxPrimitive<T>::FromCoreType(boxedObj)->GetValue();
    }
    return objHandle->GetFieldPrimitive<T>(fieldObject);
}

EtsBoolean ValueAPIGetFieldByNameBoolean(EtsObject *obj, EtsString *name)
{
    return GetFieldByNameValue<EtsBoolean>(obj, name);
}

EtsByte ValueAPIGetFieldByNameByte(EtsObject *obj, EtsString *name)
{
    return GetFieldByNameValue<EtsByte>(obj, name);
}

EtsShort ValueAPIGetFieldByNameShort(EtsObject *obj, EtsString *name)
{
    return GetFieldByNameValue<EtsShort>(obj, name);
}

EtsChar ValueAPIGetFieldByNameChar(EtsObject *obj, EtsString *name)
{
    return GetFieldByNameValue<EtsChar>(obj, name);
}

EtsInt ValueAPIGetFieldByNameInt(EtsObject *obj, EtsString *name)
{
    return GetFieldByNameValue<EtsInt>(obj, name);
}

EtsLong ValueAPIGetFieldByNameLong(EtsObject *obj, EtsString *name)
{
    return GetFieldByNameValue<EtsLong>(obj, name);
}

EtsFloat ValueAPIGetFieldByNameFloat(EtsObject *obj, EtsString *name)
{
    return GetFieldByNameValue<EtsFloat>(obj, name);
}

EtsDouble ValueAPIGetFieldByNameDouble(EtsObject *obj, EtsString *name)
{
    return GetFieldByNameValue<EtsDouble>(obj, name);
}

EtsLong ValueAPIGetArrayLength(EtsObject *obj)
{
    if (UNLIKELY(obj == nullptr)) {
        ThrowNullPointerException();
        return 0;
    }
    return EtsArray::FromEtsObject(obj)->GetLength();
}

void ValueAPISetElementObject(EtsObject *obj, EtsLong i, EtsObject *val)
{
    if (UNLIKELY(obj == nullptr)) {
        ThrowNullPointerException();
        return;
    }
    auto *arr = EtsObjectArray::FromEtsObject(obj);
    if (UNLIKELY(i < 0 || i >= static_cast<EtsLong>(arr->GetLength()))) {
        auto *executionCtx = EtsExecutionContext::GetCurrent();
        ThrowEtsException(executionCtx, PlatformTypes(executionCtx)->coreArrayIndexOutOfBoundsError,
                          "array index out of bounds");
        return;
    }
    arr->Set(i, val);
}

template <typename P, typename T>
void SetElement(EtsObject *obj, EtsLong i, T val)
{
    if (UNLIKELY(obj == nullptr)) {
        ThrowNullPointerException();
        return;
    }
    auto executionCtx = EtsExecutionContext::GetCurrent();
    if (UNLIKELY(i < 0 || i >= static_cast<EtsLong>(EtsArray::FromEtsObject(obj)->GetLength()))) {
        ThrowEtsException(executionCtx, PlatformTypes(executionCtx)->coreArrayIndexOutOfBoundsError,
                          "array index out of bounds");
        return;
    }
    [[maybe_unused]] EtsHandleScope scope(executionCtx);
    auto typeClass = obj->GetClass();
    auto *componentType = typeClass->GetComponentType();
    if (UNLIKELY(componentType == nullptr)) {
        ThrowEtsException(executionCtx, PlatformTypes(executionCtx)->coreTypeError, "object is not an array instance");
        return;
    }
    if (!componentType->IsBoxed()) {
        VMHandle<P> arrHandle(executionCtx->GetMT(), obj->GetCoreType());
        ASSERT(arrHandle.GetPtr() != nullptr);
        arrHandle->Set(i, val);
    } else {
        VMHandle<EtsObjectArray> arrHandle(executionCtx->GetMT(), obj->GetCoreType());
        ASSERT(arrHandle.GetPtr() != nullptr);
        // Don't inline boxedVal.
        // In case it is inlined, the handle may be dereferenced before
        // call Create which leads to invalid raw pointer to the managed object.
        auto *boxedVal = EtsBoxPrimitive<T>::Create(executionCtx, val);
        arrHandle->Set(i, boxedVal);
    }
}

void ValueAPISetElementBoolean(EtsObject *obj, EtsLong i, EtsBoolean val)
{
    SetElement<EtsBooleanArray>(obj, i, val);
}

void ValueAPISetElementByte(EtsObject *obj, EtsLong i, EtsByte val)
{
    SetElement<EtsByteArray>(obj, i, val);
}

void ValueAPISetElementShort(EtsObject *obj, EtsLong i, EtsShort val)
{
    SetElement<EtsShortArray>(obj, i, val);
}

void ValueAPISetElementChar(EtsObject *obj, EtsLong i, EtsChar val)
{
    SetElement<EtsCharArray>(obj, i, val);
}

void ValueAPISetElementInt(EtsObject *obj, EtsLong i, EtsInt val)
{
    SetElement<EtsIntArray>(obj, i, val);
}

void ValueAPISetElementLong(EtsObject *obj, EtsLong i, EtsLong val)
{
    SetElement<EtsLongArray>(obj, i, val);
}

void ValueAPISetElementFloat(EtsObject *obj, EtsLong i, EtsFloat val)
{
    SetElement<EtsFloatArray>(obj, i, val);
}

void ValueAPISetElementDouble(EtsObject *obj, EtsLong i, EtsDouble val)
{
    SetElement<EtsDoubleArray>(obj, i, val);
}

EtsObject *ValueAPIGetElementObject(EtsObject *obj, EtsLong i)
{
    if (UNLIKELY(obj == nullptr)) {
        ThrowNullPointerException();
        return nullptr;
    }
    auto *arr = EtsObjectArray::FromEtsObject(obj);
    if (UNLIKELY(i < 0 || i >= static_cast<EtsLong>(arr->GetLength()))) {
        auto *executionCtx = EtsExecutionContext::GetCurrent();
        ThrowEtsException(executionCtx, PlatformTypes(executionCtx)->coreArrayIndexOutOfBoundsError,
                          "array index out of bounds");
        return nullptr;
    }
    return arr->Get(i);
}

template <typename P>
typename P::ValueType GetElement(EtsObject *obj, EtsLong i)
{
    if (UNLIKELY(obj == nullptr)) {
        ThrowNullPointerException();
        return typename P::ValueType {};
    }
    auto executionCtx = EtsExecutionContext::GetCurrent();
    if (UNLIKELY(i < 0 || i >= static_cast<EtsLong>(EtsArray::FromEtsObject(obj)->GetLength()))) {
        ThrowEtsException(executionCtx, PlatformTypes(executionCtx)->coreArrayIndexOutOfBoundsError,
                          "array index out of bounds");
        return typename P::ValueType {};
    }
    [[maybe_unused]] EtsHandleScope scope(executionCtx);
    auto typeClass = obj->GetClass();
    ASSERT(typeClass != nullptr);
    auto *componentType = typeClass->GetComponentType();
    if (UNLIKELY(componentType == nullptr)) {
        ThrowEtsException(executionCtx, PlatformTypes(executionCtx)->coreTypeError, "object is not an array instance");
        return typename P::ValueType {};
    }
    if (!componentType->IsBoxed()) {
        VMHandle<P> arrHandle(executionCtx->GetMT(), obj->GetCoreType());
        ASSERT(arrHandle.GetPtr() != nullptr);
        return arrHandle->Get(i);
    }
    VMHandle<EtsObjectArray> arrHandle(executionCtx->GetMT(), obj->GetCoreType());
    ASSERT(arrHandle.GetPtr() != nullptr);
    auto *element = arrHandle->Get(i);
    if (UNLIKELY(element == nullptr)) {
        ThrowEtsException(executionCtx, PlatformTypes(executionCtx)->coreTypeError, "boxed array element is null");
        return typename P::ValueType {};
    }
    auto value = EtsBoxPrimitive<typename P::ValueType>::FromCoreType(element);
    return value->GetValue();
}

EtsBoolean ValueAPIGetElementBoolean(EtsObject *obj, EtsLong i)
{
    return GetElement<EtsBooleanArray>(obj, i);
}

EtsByte ValueAPIGetElementByte(EtsObject *obj, EtsLong i)
{
    return GetElement<EtsByteArray>(obj, i);
}

EtsShort ValueAPIGetElementShort(EtsObject *obj, EtsLong i)
{
    return GetElement<EtsShortArray>(obj, i);
}

EtsChar ValueAPIGetElementChar(EtsObject *obj, EtsLong i)
{
    return GetElement<EtsCharArray>(obj, i);
}

EtsInt ValueAPIGetElementInt(EtsObject *obj, EtsLong i)
{
    return GetElement<EtsIntArray>(obj, i);
}

EtsLong ValueAPIGetElementLong(EtsObject *obj, EtsLong i)
{
    return GetElement<EtsLongArray>(obj, i);
}

EtsFloat ValueAPIGetElementFloat(EtsObject *obj, EtsLong i)
{
    return GetElement<EtsFloatArray>(obj, i);
}

EtsDouble ValueAPIGetElementDouble(EtsObject *obj, EtsLong i)
{
    return GetElement<EtsDoubleArray>(obj, i);
}

}  // namespace ark::ets::intrinsics
