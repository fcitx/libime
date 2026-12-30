/*
 * SPDX-FileCopyrightText: 2026-2026 CSSlayer <wengxt@gmail.com>
 *
 * SPDX-License-Identifier: LGPL-2.1-or-later
 */
#ifndef _FCITX_LIBIME_PINYIN_PINYINPREEDIT_P_H_
#define _FCITX_LIBIME_PINYIN_PINYINPREEDIT_P_H_

#include <cstddef>
#include <string>
#include <utility>

namespace libime {

class PinyinPreeditPrivate {
public:
    std::string text_;
    size_t cursor_ = 0;
    std::pair<size_t, size_t> pinnedRange_ = {0, 0};
};

} // namespace libime

#endif // _FCITX_LIBIME_PINYIN_PINYINPREEDIT_P_H_
