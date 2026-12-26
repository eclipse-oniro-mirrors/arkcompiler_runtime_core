/**
 * Copyright (c) 2024-2026 Huawei Device Co., Ltd.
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
function bar(a) {
    print('TRY');
    if (a === 0) {
        print('THROW');
        throw new Error('MOCK_ERROR');
    }
}

// Called by a catch handler that the tests insert into 'bar'. Only the first call throws an error: a handler that is
// emitted inside its own try range then catches this error as well and runs twice, instead of endlessly.
let rethrowCount = 0;

globalThis.rethrowOnce = function () {
    print('INNER_CATCH');
    rethrowCount = rethrowCount + 1;
    if (rethrowCount === 1) {
        throw new Error('INNER_CATCH_ERROR');
    }
};

function foo() {
    try {
        bar(0);
    } catch (e) {
        print('OUTER_CATCH');
    }
}

foo();
