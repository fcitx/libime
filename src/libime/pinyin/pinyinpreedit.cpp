/*
 * SPDX-FileCopyrightText: 2026-2026 CSSlayer <wengxt@gmail.com>
 *
 * SPDX-License-Identifier: LGPL-2.1-or-later
 */
#include "pinyinpreedit.h"
#include <cstddef>
#include <memory>
#include <string>
#include <utility>
#include <fcitx-utils/macros.h>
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

} // namespace libime
