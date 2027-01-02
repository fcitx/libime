/*
 * SPDX-FileCopyrightText: 2026-2026 CSSlayer <wengxt@gmail.com>
 *
 * SPDX-License-Identifier: LGPL-2.1-or-later
 */
#include "pinyinpreedit.h"
#include <algorithm>
#include <cstddef>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <fcitx-utils/macros.h>
#include <fcitx-utils/utf8.h>
#include "pinyinpreedit_p.h"

namespace libime {

PinyinPreedit::PinyinPreedit()
    : d_ptr(std::make_unique<PinyinPreeditPrivate>()) {}

FCITX_DEFINE_DPTR_COPY_AND_DEFAULT_DTOR_AND_MOVE(PinyinPreedit)

const std::string &PinyinPreedit::text() const {
    FCITX_D();
    return d->text_;
}

size_t PinyinPreedit::cursor() const {
    FCITX_D();
    return d->cursor_;
}

std::pair<size_t, size_t> PinyinPreedit::pinnedRange() const {
    FCITX_D();
    return d->pinnedRange_;
}

size_t PinyinPreedit::userInputOffset(size_t offset) const {
    FCITX_D();
    auto iter = std::upper_bound(
        d->segments_.begin(), d->segments_.end(), offset,
        [](size_t value, const PinyinPreeditPrivate::Segment &seg) {
            return value < seg.textEnd;
        });
    if (iter == d->segments_.end()) {
        return d->userInputSize_;
    }
    if (offset <= iter->textStart) {
        return iter->rawStart;
    }
    const size_t rel = offset - iter->textStart;
    using Type = PinyinPreeditPrivate::Segment::Type;
    switch (iter->type) {
    case Type::Selected:
        return iter->rawStart;
    case Type::Raw:
        return iter->rawStart + rel;
    case Type::Pinyin: {
        const size_t rawLen = iter->rawEnd - iter->rawStart;
        if (rawLen <= 1) {
            return iter->rawStart;
        }
        size_t chars = 0;
        size_t bytePos = 0;
        const std::string_view segView(d->text_.data() + iter->textStart,
                                       iter->textEnd - iter->textStart);
        auto charRange = fcitx::utf8::MakeUTF8CharRange(segView);
        for (auto charIter = charRange.begin(), charEnd = charRange.end();
             charIter != charEnd && chars + 1 < rawLen; ++charIter) {
            bytePos += charIter.charLength();
            if (bytePos > rel) {
                break;
            }
            ++chars;
        }
        return iter->rawStart + chars;
    }
    case Type::Shuangpin:
        return rel < iter->splitOffset ? iter->rawStart : iter->rawStart + 1;
    }
    return iter->rawStart;
}

} // namespace libime
