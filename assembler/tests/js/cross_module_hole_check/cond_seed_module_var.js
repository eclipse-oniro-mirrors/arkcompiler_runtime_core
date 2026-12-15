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
 * Entry-seed soundness (module variable, MODULE_LOCAL kind): the same
 * conditional-store pattern as cond_seed.js but on an EXPORTED module
 * variable (stmodulevar / ldlocalmodulevar path) — the frontend records the
 * same module-level var_id for these throws/stores, so the CFG must-analysis
 * must withhold the seed. Both throws must survive opt-level 2.
 */
const make = (c) => {
    if (c) {
        mod = 1; // conditional store to an exported module variable
    }
    return () => mod; // read-side throw must be kept (mod is in TDZ)
};

make(false)(); // runs inside mod's TDZ

export let mod = 0; // declaration last: the call above executes inside mod's TDZ
