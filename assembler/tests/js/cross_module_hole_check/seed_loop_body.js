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
 * UNCONDITIONAL and dominates the loop, so at the arrow's definefunc inside
 * the loop body tmp is non-hole on every path — the store must seed the
 * nested arrow through the loop header (the back edge must not lose the
 * fact) and the arrow's read-side throw must be ELIMINATED. Only make's
 * write-side throw remains. A bottom-started (least-fixpoint) dataflow
 * would empty the loop header's IN via the initially-empty back-edge OUT
 * and wrongly keep the read-side throw.
 */
const make = (n) => {
    const o = {};
    tmp = 1; // unconditional store: dominates the loop below
    while (n > 0) {
        n--;
        o.f = () => tmp; // definefunc INSIDE the loop body (after the back edge)
    }
    return o.f;
};

make(1)();

let tmp = 0; // declaration last: make(1)() runs inside tmp's TDZ (static fixture)
