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
 * Entry-seed PRECISION, INHERITED seed through try/catch (positive): the
 * unconditional store `tmp = 1` in func_main dominates make's definefunc, so
 * make's entry seed is {tmp}; make itself contains NO store of tmp, and its
 * arrow is defined after an inner try/catch. The inherited seed must survive
 * the try/catch (the handler starts from the try entry's must-state, which
 * carries the entry seed) and seed the arrow — the read-side throw must be
 * ELIMINATED. Only func_main's write-side throw remains.
 */
tmp = 1; // unconditional store in func_main: seeds make via its definefunc

const make = (n) => {
    const o = {};
    try {
        n(); // may throw inside the region
    } catch (e) {
        // empty handler
    }
    o.f = () => tmp; // definefunc after the try/catch; no local store of tmp
    return o.f;
};

make(0)();

let tmp = 0; // declaration last (static fixture)
