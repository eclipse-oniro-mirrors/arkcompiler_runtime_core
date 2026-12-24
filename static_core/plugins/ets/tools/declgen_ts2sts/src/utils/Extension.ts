/*
 * Copyright (c) 2022-2026 Huawei Device Co., Ltd.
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

/**
 * File extensions handled by declgen.
 *
 * Inputs keep the `.ts`/`.d.ts`/`.ets`/`.d.ets` suffixes that `ohos-typescript`
 * understands natively; every emitted declaration output uses the new `.d.ats`
 * suffix (see `convertToDatsFileName`).
 */
export const enum Extension {
  ETS = '.ets',
  DETS = '.d.ets',
  TS = '.ts',
  DTS = '.d.ts',
  /** Suffix of every emitted declaration output. */
  DATS = '.d.ats'
}
