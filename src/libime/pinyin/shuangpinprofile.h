/*
 * SPDX-FileCopyrightText: 2017-2017 CSSlayer <wengxt@gmail.com>
 *
 * SPDX-License-Identifier: LGPL-2.1-or-later
 */
#ifndef _FCITX_LIBIME_PINYIN_SHUANGPINPROFILE_H_
#define _FCITX_LIBIME_PINYIN_SHUANGPINPROFILE_H_

#include <istream>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <fcitx-utils/macros.h>
#include <libime/pinyin/libimepinyin_export.h>
#include <libime/pinyin/pinyincorrectionprofile.h>
#include <libime/pinyin/pinyinencoder.h>

namespace libime {

enum class ShuangpinBuiltinProfile {
    Ziranma,
    MS,
    Ziguang,
    ABC,
    Zhongwenzhixing,
    PinyinJiajia,
    Xiaohe,
    GB,
};

class ShuangpinProfilePrivate;

class LIBIMEPINYIN_EXPORT ShuangpinProfile {
public:
    using TableType =
        std::map<std::string, std::multimap<PinyinSyllable, PinyinFuzzyFlags>>;
    using ValidInputSetType = std::set<char>;
    explicit ShuangpinProfile(ShuangpinBuiltinProfile profile);
    explicit ShuangpinProfile(std::istream &in);

    /**
     * @deprecated Shuangpin correction is now handled via
     * PinyinIME::setCorrectionProfile(); the correctionProfile parameter is
     * ignored.
     */
    LIBIMEPINYIN_DEPRECATED explicit ShuangpinProfile(
        ShuangpinBuiltinProfile profile,
        const PinyinCorrectionProfile *correctionProfile);
    /**
     * @deprecated Shuangpin correction is now handled via
     * PinyinIME::setCorrectionProfile(); the correctionProfile parameter is
     * ignored.
     */
    LIBIMEPINYIN_DEPRECATED explicit ShuangpinProfile(
        std::istream &in, const PinyinCorrectionProfile *correctionProfile);

    FCITX_DECLARE_VIRTUAL_DTOR_COPY_AND_MOVE(ShuangpinProfile)

    const TableType &table() const;
    const ValidInputSetType &validInput() const;
    const ValidInputSetType &validInitial() const;

private:
    void buildShuangpinTable();
    std::unique_ptr<ShuangpinProfilePrivate> d_ptr;
    FCITX_DECLARE_PRIVATE(ShuangpinProfile);
};
} // namespace libime

#endif // _FCITX_LIBIME_PINYIN_SHUANGPINPROFILE_H_
