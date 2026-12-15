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
 * Entry-seed PRECISION, INHERITED seed + loop shape (positive): the
 * unconditional store `tmp = 1` in func_main dominates make's definefunc, so
 * make's entry seed is {tmp}; make itself contains NO store of tmp — the
 * seed must survive make's loop header (the back edge must not lose the
 * inherited fact) and seed the arrow defined inside the loop body. The
 * arrow's read-side throw must be ELIMINATED; only func_main's write-side
 * throw remains.
 */
tmp = 1; // unconditional store in func_main: seeds make via its definefunc

const make = (n) => {
    const o = {};
    while (n > 0) {
        n--;
        o.f = () => tmp; // definefunc INSIDE the loop body; no local store of tmp
    }
    return o.f;
};

make(1)();

let tmp = 0; // declaration last (static fixture)
