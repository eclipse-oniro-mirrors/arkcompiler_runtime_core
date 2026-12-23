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

#include <cctype>
#include "handle_scope.h"
#include "include/mem/panda_containers.h"
#include "libarkbase/macros.h"
#include "libarkbase/mem/mem.h"
#include "mem/vm_handle.h"
#include "types/ets_array.h"
#include "types/ets_box_primitive.h"
#include "types/ets_box_primitive-inl.h"
#include "types/ets_class.h"
#include "types/ets_method.h"
#include "types/ets_object.h"
#include "types/ets_type.h"
#include "types/ets_type_comptime_traits.h"
#include "types/ets_typeapi_method.h"
#include "types/ets_typeapi_type.h"

namespace ark::ets::intrinsics {

namespace {
// NOTE: requires parent handle scope
// Build the argument vector for `meth`/`recv`/`args` in the calling convention
// expected by Method::Invoke (receiver first for instance methods, then boxed
// primitives). On failure a pending exception is set (NullPointerException for
// a null receiver on an instance method); an empty result is valid for a
// static no-arg method, so callers must check HasPendingException rather than
// empty().
PandaVector<Value> BuildInvokeArguments(EtsMethod *meth, EtsObject *recv, EtsArray *args)
{
    size_t methArgsCount = meth->GetNumArgs();
    PandaVector<Value> realArgs {methArgsCount};
    size_t firstRealArg = 0;
    if (!meth->IsStatic()) {
        if (UNLIKELY(recv == nullptr)) {
            ThrowNullPointerException();
            return {};
        }
        realArgs[0] = Value(recv->GetCoreType());
        firstRealArg = 1;
    }

    // `args` may be null for a zero-arg call; treat it as an empty array.
    size_t argsLength = (args != nullptr) ? args->GetLength() : 0;
    if (methArgsCount - firstRealArg != argsLength) {
        UNREACHABLE();
    }

    for (size_t i = 0; i < argsLength; i++) {
        // issue #14003
        // SUPPRESS_CSA_NEXTLINE(alpha.core.WasteObjHeader)
        auto arg = args->GetCoreType()->Get<ObjectHeader *>(i);
        auto argType = meth->GetArgType(firstRealArg + i);
        if (argType == EtsType::OBJECT) {
            realArgs[firstRealArg + i] = Value(arg);
            continue;
        }
        EtsPrimitiveTypeEnumToComptimeConstant(argType, [&](auto type) -> void {
            using T = EtsTypeEnumToCppType<decltype(type)::value>;
            realArgs[firstRealArg + i] =
                Value(EtsBoxPrimitive<T>::FromCoreType(EtsObject::FromCoreType(arg))->GetValue());
        });
    }
    return realArgs;
}

EtsObject *TypeAPIMethodInvokeImplementation(EtsExecutionContext *executionCtx, EtsMethod *meth, EtsObject *recv,
                                             EtsArray *args)
{
    if (UNLIKELY(meth == nullptr)) {
        ThrowNullPointerException();
        return nullptr;
    }
    if (meth->IsAbstract()) {
        if (UNLIKELY(recv == nullptr)) {
            ThrowNullPointerException();
            return nullptr;
        }
        meth = recv->GetClass()->ResolveVirtualMethod(meth);
    }
    if (UNLIKELY(meth == nullptr)) {
        ThrowNullPointerException();
        return nullptr;
    }

    auto realArgs = BuildInvokeArguments(meth, recv, args);
    if (UNLIKELY(executionCtx->GetMT()->HasPendingException())) {
        return nullptr;
    }

    ASSERT(meth->GetPandaMethod()->GetNumArgs() == realArgs.size());
    auto res = meth->GetPandaMethod()->Invoke(executionCtx->GetMT(), realArgs.data());
    if (res.IsReference()) {
        return EtsObject::FromCoreType(res.GetAs<ObjectHeader *>());
    }

    if (meth->GetReturnValueType() == EtsType::VOID) {
        return nullptr;
    }

    ASSERT(res.IsPrimitive());
    // CC-OFFNXT(G.FMT.14-CPP) project code style
    return EtsPrimitiveTypeEnumToComptimeConstant(meth->GetReturnValueType(), [&](auto type) -> EtsObject * {
        using T = EtsTypeEnumToCppType<decltype(type)::value>;
        return EtsBoxPrimitive<T>::Create(executionCtx, res.GetAs<T>());
    });
}

EtsMethod *GetEtsMethod(ObjectHeader *methodTypeObj)
{
    if (UNLIKELY(methodTypeObj == nullptr)) {
        ThrowNullPointerException();
        return nullptr;
    }
    auto *methodType = EtsTypeAPIType::FromCoreType(methodTypeObj);
    return EtsMethod::FromTypeDescriptor(methodType->GetRuntimeTypeDescriptor()->GetMutf8(),
                                         methodType->GetContextLinker());
}
}  // namespace

extern "C" {
EtsObject *TypeAPIMethodInvoke(ObjectHeader *methodTypeObj, EtsObject *recv, EtsArray *args)
{
    auto executionCtx = EtsExecutionContext::GetCurrent();
    [[maybe_unused]] EtsHandleScope scope {executionCtx};
    EtsHandle<EtsObject> recvHandle {executionCtx, recv};
    EtsHandle<EtsArray> argsHandle {executionCtx, args};
    // this method shouldn't trigger gc, because class is loaded,
    // however static analyzer blames this line
    auto *meth = GetEtsMethod(methodTypeObj);
    if (UNLIKELY(meth == nullptr)) {
        return nullptr;
    }
    return TypeAPIMethodInvokeImplementation(executionCtx, meth, recvHandle.GetPtr(), argsHandle.GetPtr());
}

EtsObject *TypeAPIMethodInvokeConstructor(ObjectHeader *methodTypeObj, EtsArray *args)
{
    auto *executionCtx = EtsExecutionContext::GetCurrent();
    [[maybe_unused]] EtsHandleScope scope {executionCtx};
    EtsHandle<EtsArray> argsHandle {executionCtx, args};

    auto *meth = GetEtsMethod(methodTypeObj);
    if (UNLIKELY(meth == nullptr)) {
        return nullptr;
    }
    ASSERT(meth->IsConstructor());
    auto klass = meth->GetClass()->GetRuntimeClass();
    auto initedObj = ObjectHeader::Create(executionCtx->GetMT(), klass);
    if (UNLIKELY(initedObj == nullptr)) {
        ASSERT(executionCtx->GetMT()->HasPendingException());
        return nullptr;
    }
    ASSERT(initedObj->ClassAddr<Class>() == klass);
    VMHandle<EtsObject> ret {executionCtx->GetMT(), initedObj};
    TypeAPIMethodInvokeImplementation(executionCtx, meth, ret.GetPtr(), argsHandle.GetPtr());
    return ret.GetPtr();
}
}

}  // namespace ark::ets::intrinsics
