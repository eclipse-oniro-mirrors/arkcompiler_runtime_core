/*
 * Copyright (c) 2025-2026 Huawei Device Co., Ltd.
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


Promise.resolve('Test passed.')
  .finally(() => {
    return Promise.resolve('Test failed. the resolve is ignored');
  })
  .then((value: string) => {
    console.log(value);
  });

class Cleanup implements PromiseLike<string> {
    public completed: boolean = false;
    private error: Error | undefined;

    constructor(error?: Error) {
        this.error = error;
    }

    then<U, E>(onFulfilled?: (value: string) => U | PromiseLike<U>,
               onRejected?: (error: Error) => E | PromiseLike<E>) {
        const result = Promise.resolve().then<string>(() => {
            this.completed = true;
            const error = this.error;
            if (error !== undefined) {
                throw error;
            }
            return 'cleanup';
        });
        return result.then<U, E>(onFulfilled!, onRejected);
    }
}

async function checkFinally(): Promise<void> {
    const cleanup = new Cleanup();
    const value = await Promise.resolve('origin').finally(() => cleanup);
    if (!cleanup.completed || value !== 'origin') {
        throw new Error('Expected cleanup to complete before restoring the original value');
    }

    const original = new Error('original');
    const afterRejection = new Cleanup();
    const reason = await Promise.reject<string>(original).finally(() => afterRejection).catch((e: Error) => e);
    if (!afterRejection.completed || reason !== original) {
        throw new Error('Expected cleanup to complete before restoring the original rejection');
    }

    const failure = new Error('cleanup failed');
    const failedCleanup = new Cleanup(failure);
    const error = await Promise.resolve('origin').finally(() => failedCleanup).catch((e: Error) => e);
    if (error !== failure) {
        throw new Error('Expected the cleanup rejection to replace the original value');
    }
}

Promise.resolve().then(() => checkFinally()).then<void, void>(() => {
    console.log('Test passed.');
}, (error: Error) => {
    console.log('Test failed. ' + error.message);
});
