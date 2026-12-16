/**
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

#include "json_builder.h"

#include "libarkbase/utils/string_helpers.h"

#include <algorithm>

using ark::helpers::string::Format;

namespace ark {
void JsonEscape(std::ostream &os, std::string_view string)
{
    os << '"';

    while (!string.empty()) {
        auto iter = std::find_if(string.begin(), string.end(), [](char ch) {
            auto uc = static_cast<unsigned char>(ch);
            return uc == '"' || uc == '\\' || uc < ' ';
        });
        auto pos = iter - string.begin();

        os << string.substr(0, pos);

        if (iter == string.end()) {
            break;
        }

        os << '\\';

        auto ch = static_cast<unsigned char>(*iter);
        switch (ch) {
            case '"':
            case '\\':
                os << static_cast<char>(ch);
                break;
            case '\b':
                os << 'b';
                break;
            case '\f':
                os << 'f';
                break;
            case '\n':
                os << 'n';
                break;
            case '\r':
                os << 'r';
                break;
            case '\t':
                os << 't';
                break;
            default:
                os << Format("u%04X", static_cast<int>(ch));  // NOLINT(cppcoreguidelines-pro-type-vararg)
                break;
        }

        string.remove_prefix(pos + 1);
    }

    os << '"';
}

std::string EcmaDigitsToString(const std::string &digits, int n)
{
    const int k = static_cast<int>(digits.size());  // number of significant digits
    std::string result;
    // 21: the maximum decimal exponent for the plain notation
    if (0 < n && n <= 21) {  // NOLINT(readability-magic-numbers)
        if (k <= n) {
            // 6. The digits followed by n-k zeroes.
            result.append(digits);
            result.append(static_cast<size_t>(n - k), '0');
        } else {
            // 7. The first n digits, '.', then the remaining digits.
            result = digits.substr(0, static_cast<size_t>(n));
            result += '.';
            result += digits.substr(static_cast<size_t>(n));
        }
        // -6: the minimum decimal exponent for the plain notation
    } else if (-6 < n && n <= 0) {  // NOLINT(readability-magic-numbers)
        // 8. "0.", -n zeroes, then the digits.
        result = "0.";
        result.append(static_cast<size_t>(-n), '0');
        result.append(digits);
    } else {
        // 9. One digit, optionally '.' with the remaining digits, 'e', the sign of n-1, then
        // abs(n-1) without leading zeroes.
        if (k == 1) {
            result.append(digits);
        } else {
            result = digits.substr(0, 1U) + "." + digits.substr(1U);
        }
        result += 'e';
        if (n >= 1) {
            result += '+';
        }
        result += std::to_string(n - 1);
    }
    return result;
}
}  // namespace ark
