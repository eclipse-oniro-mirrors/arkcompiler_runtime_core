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

#ifndef PANDA_LIBPANDABASE_UTILS_JSON_BUILDER_H
#define PANDA_LIBPANDABASE_UTILS_JSON_BUILDER_H

#include <array>
#if __has_include(<charconv>)
#include <charconv>
#endif
#include <cmath>
#include <cstddef>
#include <cstdlib>
#include <functional>
#include <limits>
#include <locale>
#include <ostream>
#include <sstream>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include "libarkbase/macros.h"

WEAK_FOR_LTO_START

namespace ark {
class JsonArrayBuilder;
class JsonObjectBuilder;
PANDA_PUBLIC_API void JsonEscape(std::ostream & /* os */, std::string_view /* string */);

PANDA_PUBLIC_API std::string EcmaDigitsToString(const std::string &digits, int n);

namespace internal {
template <typename T>
std::string ShortestScientificFallback(T value)
{
    // Older SDK hosts lack floating-point to_chars. Keep both conversions in the classic locale.
    std::ostringstream output;
    output.imbue(std::locale::classic());
    output << std::scientific;
    std::istringstream input;
    input.imbue(std::locale::classic());
    auto roundTrips = [&input, value](const std::string &text) {
        input.clear();
        input.str(text);
        T parsed {};
        return (input >> parsed) && parsed == value;
    };
    int exponent = 0;
    const double powerOfTwoFraction = 0.5;
    const bool powerOfTwo = std::frexp(std::abs(value), &exponent) == powerOfTwoFraction;
    for (int precision = 0; precision < std::numeric_limits<T>::max_digits10; ++precision) {
        output.str({});
        output.precision(precision);
        output << value;
        auto text = output.str();
        if (roundTrips(text)) {
            return text;
        }
        // At powers of two the rounding interval is wider on the side away from zero.
        // A carry past 9 would produce a shorter candidate already checked above.
        if (!powerOfTwo) {
            continue;
        }
        const auto exponentPos = text.find('e');
        if (exponentPos == std::string::npos || exponentPos == 0 || text[exponentPos - 1U] == '9') {
            continue;
        }
        ++text[exponentPos - 1U];
        if (roundTrips(text)) {
            return text;
        }
    }
    return {};
}
}  // namespace internal

template <typename T, std::enable_if_t<std::is_floating_point_v<T>, int> = 0>
std::string ShortestDecimalString(T value)
{
    if (std::isnan(value)) {
        return "NaN";
    }
    if (std::isinf(value)) {
        return value > 0 ? "Infinity" : "-Infinity";
    }
    if (value == 0) {  // also converts -0.0 to "0"
        return "0";
    }

#if __has_include(<charconv>) && ((defined(_LIBCPP_VERSION) && _LIBCPP_VERSION >= 14000) || \
                                  (defined(_GLIBCXX_RELEASE) && _GLIBCXX_RELEASE >= 11) || defined(_MSC_VER))
    constexpr size_t BUFFER_SIZE = 64;
    std::array<char, BUFFER_SIZE> buffer {};
    auto [end, error] = std::to_chars(buffer.begin(), buffer.end(), value, std::chars_format::scientific);
    if (error != std::errc()) {
        return {};
    }
    const std::string_view text(buffer.data(), end - buffer.data());
#else
    const auto scientific = internal::ShortestScientificFallback(value);
    if (scientific.empty()) {
        return {};
    }
    const std::string_view text(scientific);
#endif
    const bool negative = text[0] == '-';
    const std::string_view mantissa = negative ? text.substr(1U) : text;
    const auto exponentPos = mantissa.find('e');
    if (exponentPos == std::string_view::npos) {
        return {};
    }

    // The significant digits without the decimal point.
    std::string digits;
    for (const char c : mantissa.substr(0U, exponentPos)) {
        if (c != '.') {
            digits.push_back(c);
        }
    }
    // value = 0.digits * 10^n.
    constexpr int DECIMAL_BASE = 10;
    const auto exponentText = mantissa.substr(exponentPos + 1U);
    const auto exponent = static_cast<int>(std::strtol(exponentText.data(), nullptr, DECIMAL_BASE));
    std::string result = EcmaDigitsToString(digits, exponent + 1);
    if (negative) {
        result.insert(result.begin(), '-');
    }
    return result;
}

template <char START_DELIMITER, char END_DELIMITER>
class JsonBuilderBase {
public:
    JsonBuilderBase()
    {
        ss_.setf(std::stringstream::boolalpha);
        ss_ << START_DELIMITER;
    }

    std::string Build() &&
    {
        ss_ << END_DELIMITER;
        return ss_.str();
    }

protected:
    void Entry()
    {
        if (firstEntry_) {
            firstEntry_ = false;
        } else {
            ss_ << ',';
        }
    }

    template <typename T>
    void Append(T &&value)
    {
        ss_ << (std::forward<T>(value));
    }

    void Stringify(std::nullptr_t)
    {
        ss_ << "null";
    }

    template <typename T, std::enable_if_t<std::is_integral_v<T>, int> = 0>
    void Stringify(T integral)
    {
        ss_ << integral;
    }

    template <typename T, std::enable_if_t<std::is_floating_point_v<T>, int> = 0>
    void Stringify(T number)
    {
        if (std::isnan(number)) {
            ss_ << "\"NaN\"";
        } else if (std::isinf(number)) {
            if (number > 0) {
                ss_ << "\"Infinity\"";
            } else {
                ss_ << "\"-Infinity\"";
            }
        } else {
            ss_ << ShortestDecimalString(number);
        }
    }

    void Stringify(std::string_view string)
    {
        JsonEscape(ss_, string);
    }

    void Stringify(const char *string)
    {
        JsonEscape(ss_, string);
    }

    template <typename T, std::enable_if_t<std::is_invocable_v<T, JsonArrayBuilder &>, int> = 0>
    void Stringify(T &&array);

    template <typename T, std::enable_if_t<std::is_invocable_v<T, JsonObjectBuilder &>, int> = 0>
    void Stringify(T &&object);

private:
    std::stringstream ss_;
    bool firstEntry_ {true};
};

class JsonArrayBuilder : public JsonBuilderBase<'[', ']'> {
public:
    template <typename T>
    JsonArrayBuilder &Add(T &&value) &
    {
        Entry();
        Stringify(std::forward<T>(value));
        return *this;
    }

    template <typename T>
    JsonArrayBuilder &&Add(T &&value) &&
    {
        Add(std::forward<T>(value));
        return std::move(*this);
    }
};

// Trick CodeChecker (G.FMT.03).
using JsonObjectBuilderBase = JsonBuilderBase<'{', '}'>;

class JsonObjectBuilder : public JsonObjectBuilderBase {
public:
    template <typename T>
    JsonObjectBuilder &AddProperty(std::string_view key, T &&value) &
    {
        Entry();
        Stringify(key);
        Append(":");
        Stringify(std::forward<T>(value));
        return *this;
    }

    template <typename T>
    JsonObjectBuilder &&AddProperty(std::string_view key, T &&value) &&
    {
        AddProperty(key, std::forward<T>(value));
        return std::move(*this);
    }
};

template <char START_DELIMITER, char END_DELIMITER>
template <typename T, std::enable_if_t<std::is_invocable_v<T, JsonArrayBuilder &>, int>>
void JsonBuilderBase<START_DELIMITER, END_DELIMITER>::Stringify(T &&array)
{
    JsonArrayBuilder builder;
    std::invoke(std::forward<T>(array), builder);
    ss_ << std::move(builder).Build();
}

template <char START_DELIMITER, char END_DELIMITER>
template <typename T, std::enable_if_t<std::is_invocable_v<T, JsonObjectBuilder &>, int>>
void JsonBuilderBase<START_DELIMITER, END_DELIMITER>::Stringify(T &&object)
{
    JsonObjectBuilder builder;
    std::invoke(std::forward<T>(object), builder);
    ss_ << std::move(builder).Build();
}
}  // namespace ark

WEAK_FOR_LTO_END

#endif  // PANDA_LIBPANDABASE_UTILS_JSON_BUILDER_H
