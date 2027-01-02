/*
 * SPDX-FileCopyrightText: 2026-2026 CSSlayer <wengxt@gmail.com>
 *
 * SPDX-License-Identifier: LGPL-2.1-or-later
 */
#ifndef _FCITX_LIBIME_PINYIN_PINYINPREEDIT_P_H_
#define _FCITX_LIBIME_PINYIN_PINYINPREEDIT_P_H_

#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace libime {

class PinyinPreeditPrivate {
public:
    struct Segment {
        enum class Type : uint8_t {
            Selected,
            Raw,
            Pinyin,
            Shuangpin,
        };

        size_t textStart = 0;
        size_t textEnd = 0;
        size_t rawStart = 0;
        size_t rawEnd = 0;
        uint8_t splitOffset = 0;
        Type type = Type::Raw;
    };

    std::string text_;
    size_t cursor_ = 0;
    size_t userInputSize_ = 0;
    std::pair<size_t, size_t> pinnedRange_ = {0, 0};
    std::vector<Segment> segments_;
};

} // namespace libime

#endif // _FCITX_LIBIME_PINYIN_PINYINPREEDIT_P_H_
