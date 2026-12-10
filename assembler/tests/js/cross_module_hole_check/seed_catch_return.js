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
 * Entry-seed PRECISION, RETURNUNDEFINED terminator shape (positive): the
 * catch handler ends with `return` (emitted as returnundefined, which carries
 * no InstFlags::RETURN — asm_isapi.rb's `return?` matches only the `return`
 * mnemonic). The handler never falls through, so the join after the try/catch
 * has no edge from the handler and the dominating store `tmp = 1` must seed
 * the arrow defined after it — the read-side throw must be ELIMINATED. With
 * the spurious fallthrough edge the handler's bottom state intersected the
 * join and wrongly kept the read-side throw.
 */
const make = (c) => {
    tmp = 1; // unconditional store: dominates the try region below
    try {
        c(); // may throw inside the region
    } catch (e) {
        return undefined; // emitted as returnundefined: the handler does not fall through
    }
    return () => tmp; // definefunc AFTER the try/catch
};

make(0)();

let tmp = 0; // declaration last (static fixture)
