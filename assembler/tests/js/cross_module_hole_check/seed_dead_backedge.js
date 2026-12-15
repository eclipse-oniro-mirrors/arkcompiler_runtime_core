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
 * Entry-seed SOLVER CONVERGENCE regression (P0): `break LABEL` leaves its
 * continuation as dead code whose while-0 back edge still targets a LIVE
 * loop header. Joining that never-executed predecessor anchored the nested
 * header's must-state to its bottom while its own dead stores re-injected
 * facts, and the seed solve oscillated between the two fixpoints forever —
 * es2abc hung compiling exactly this shape (found by running test262
 * S12.8_A4_T2 through the ArkSteed VM). The fixture only builds if the
 * compile terminates; the store before the loops must still seed the arrow
 * defined after them, so only make's write-side throw remains.
 */
const make = (n) => {
    tmp = 1; // unconditional store: dominates both loops
    LABEL_DO : do {
        LABEL_IN : n++;
        if (n === 10) {
            return undefined;
        }
        LABEL_NESTED : do {
            n++;
            break LABEL_NESTED;
            n = 99; // dead code: its while-0 back edge targets the live nested header
        } while (0);
    } while (0);
    return () => tmp; // definefunc after the loops: seeded by the dominating store
};

make(1)();

let tmp = 0; // declaration last (static fixture)
