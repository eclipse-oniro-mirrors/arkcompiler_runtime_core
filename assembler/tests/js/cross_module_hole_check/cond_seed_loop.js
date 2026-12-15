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
 * Entry-seed soundness (loop shape): a store inside a loop that executes ZERO
 * times (n=0) precedes the arrow's definefunc only in linear instruction
 * order — the loop condition guards it, so the store must NOT seed the nested
 * function. Both throws must survive opt-level 2: make's write-side throw
 * AND the arrow's read-side throw.
 */
const make = (n) => {
    while (n > 0) {
        n--;
        tmp = 1; // guarded by the loop condition: zero iterations at n=0
    }
    return () => tmp; // read-side throw must be kept (tmp is in TDZ)
};

make(0); // closure created with the loop body never executed

let tmp = 0; // declaration last: the call above executes inside tmp's TDZ
