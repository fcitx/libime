/*
 * SPDX-FileCopyrightText: 2026-2026 CSSlayer <wengxt@gmail.com>
 *
 * SPDX-License-Identifier: LGPL-2.1-or-later
 */
#ifndef _FCITX_LIBIME_PINYIN_PINYINPREEDIT_H_
#define _FCITX_LIBIME_PINYIN_PINYINPREEDIT_H_

#include <cstddef>
#include <memory>
#include <string>
#include <utility>
#include <fcitx-utils/macros.h>
#include <libime/pinyin/libimepinyin_export.h>

namespace libime {

class PinyinContext;
class PinyinPreeditPrivate;

/**
 * Rich preedit information produced by PinyinContext.
 *
 * @since 1.1.19
 */
class LIBIMEPINYIN_EXPORT PinyinPreedit {
    friend class PinyinContext;

public:
    PinyinPreedit();
    FCITX_DECLARE_VIRTUAL_DTOR_COPY_AND_MOVE(PinyinPreedit)

    /// Mixed preedit text (selected hanzi + pinyin).
    const std::string &text() const;

    /// Byte offset of the cursor in text().
    size_t cursor() const;

    /**
     * Byte range [start, end) in text() covering the active pinned pinyin
     * segments, or {0, 0} when there is no active pin.
     */
    std::pair<size_t, size_t> pinnedRange() const;

    /**
     * Map a byte offset in text() back to the corresponding byte offset in
     * PinyinContext::userInput(), suitable for passing to
     * PinyinContext::setCursor().
     *
     * Offsets past text().size() are clamped to text().size().
     */
    size_t userInputOffset(size_t offset) const;

private:
    std::unique_ptr<PinyinPreeditPrivate> d_ptr;
    FCITX_DECLARE_PRIVATE(PinyinPreedit);
};

} // namespace libime

#endif // _FCITX_LIBIME_PINYIN_PINYINPREEDIT_H_
