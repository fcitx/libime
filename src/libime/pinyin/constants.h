/*
 * SPDX-FileCopyrightText: 2017-2017 CSSlayer <wengxt@gmail.com>
 *
 * SPDX-License-Identifier: LGPL-2.1-or-later
 */
#ifndef _FCITX_LIBIME_PINYIN_CONSTANTS_H_
#define _FCITX_LIBIME_PINYIN_CONSTANTS_H_

#include <numbers>

namespace libime {
constexpr float PINYIN_DISTANCE_PENALTY_FACTOR = 1.8;
constexpr int PINYIN_ADVACNED_TYPO_FUZZY_FACTOR = 5;
constexpr int PINYIN_CORRECTION_FUZZY_FACTOR = 10;
// log10(0.5) = -ln(2) / ln(10)
constexpr float PINYIN_FUZZY_COST = static_cast<float>(
    -std::numbers::ln2_v<double> / std::numbers::ln10_v<double>);
} // namespace libime

#endif // _FCITX_LIBIME_PINYIN_CONSTANTS_H_
