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
 * Entry-seed soundness regression: a CONDITIONAL store that precedes the
 * nested function's definefunc only in LINEAR instruction order must NOT
 * seed the nested function. `make(false)()` runs inside tmp's TDZ (the
 * declaration is the last statement), the if-branch is skipped, so the
 * arrow's read-side throw must survive opt-level 2 (the default): 2 throws
 * in total (make's write-side throw + the arrow's read-side throw).
 */
const make = (c) => {
    if (c) {
        tmp = 1; // conditional store: not executed when c is false
    }
    return () => tmp; // read-side throw must be kept (tmp is in TDZ here)
};

make(false)();

let tmp = 0; // declaration last: the call above executes inside tmp's TDZ
