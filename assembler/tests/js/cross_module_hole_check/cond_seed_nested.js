/*
 * Copyright (c) 2026 Huawei Device Co., Ltd.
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

/*
 * Entry-seed soundness (nested closures, fixpoint): the conditional store
 * lives in the OUTERMOST function; the read happens in a doubly-nested
 * arrow. The seed fixpoint must propagate the (empty) must-fact through BOTH
 * nesting levels: the outer conditional store must NOT seed the middle
 * arrow, and the middle arrow's empty entry seed must in turn withhold any
 * seed from the inner arrow. Both throws must survive opt-level 2.
 */
const outer = (c) => {
    if (c) {
        tmp = 1; // conditional store in the outermost function
    }
    return () => () => tmp; // middle arrow's definefunc; inner arrow reads tmp
};

outer(false)(); // creates the middle arrow's closure (which creates the inner
// arrow) inside tmp's TDZ — the inner arrow itself is never called here

let tmp = 0; // declaration last: the call above executes inside tmp's TDZ
