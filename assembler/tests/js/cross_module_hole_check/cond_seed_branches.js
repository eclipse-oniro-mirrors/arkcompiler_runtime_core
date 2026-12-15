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
 * Entry-seed precision (no over-blocking): BOTH branches of the if store to
 * tmp, so on EVERY path from make's entry to the arrow's definefunc a store
 * executed — the must-analysis (join of predecessor OUTs) still seeds the
 * nested function and eliminates the arrow's read-side throw. Only the two
 * write-side throws (one per branch, guarding the write target) must remain.
 */
const make = (c) => {
    if (c) {
        tmp = 1;
    } else {
        tmp = 2;
    }
    return () => tmp; // read-side throw must be ELIMINATED (store on every path)
};

make(false);

let tmp = 0; // declaration last
