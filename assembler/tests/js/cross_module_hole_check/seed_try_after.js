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
 * Entry-seed PRECISION, try/catch shape (positive): the store `tmp = 1` is
 * UNCONDITIONAL and precedes the try region, so it dominates the try entry;
 * the arrow's definefunc is after the try/catch. An exception can only be
 * thrown INSIDE the region, and every region point's must-state contains the
 * region entry's, so the store must still seed the arrow (catch handler IN =
 * try entry IN) and the read-side throw must be ELIMINATED. Only make's
 * write-side throw remains. With the old bottom catch entry the handler's
 * empty state intersected the join after the try/catch and wrongly kept the
 * read-side throw.
 */
const make = (c) => {
    tmp = 1; // unconditional store: dominates the try region below
    try {
        c(); // may throw inside the region
    } catch (e) {
        // empty handler: falls through with the try entry's state
    }
    return () => tmp; // definefunc AFTER the try/catch
};

make(0)();

let tmp = 0; // declaration last (static fixture)
