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
 * Entry-seed PRECISION, loop shape (positive): the store `tmp = 1` is
 * UNCONDITIONAL and dominates the loop, so at the arrow's definefunc AFTER
 * the loop tmp is non-hole on every path (including the zero-iteration
 * path, which still passes the store before the header) — the store must
 * seed the nested arrow and the arrow's read-side throw must be ELIMINATED.
 * Only make's write-side throw remains.
 */
const make = (n) => {
    tmp = 1; // unconditional store: dominates the loop below
    while (n > 0) {
        n--;
    }
    return () => tmp; // definefunc AFTER the loop
};

make(0)(); // zero loop iterations — the store still executed before the header

let tmp = 0; // declaration last (static fixture)
