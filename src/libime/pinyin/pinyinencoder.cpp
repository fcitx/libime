/*
 * SPDX-FileCopyrightText: 2017-2017 CSSlayer <wengxt@gmail.com>
 *
 * SPDX-License-Identifier: LGPL-2.1-or-later
 */
#include "pinyinencoder.h"
#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <initializer_list>
#include <iterator>
#include <queue>
#include <ranges>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <tuple>
#include <unordered_map>
#include <utility>
#include <vector>
#include <boost/bimap.hpp>
#include <boost/container/small_vector.hpp>
#include <boost/container/static_vector.hpp>
#include <fcitx-utils/charutils.h>
#include <fcitx-utils/log.h>
#include <fcitx-utils/stringutils.h>
#include "libime/core/segmentgraph.h"
#include "constants.h"
#include "pinyincorrectionprofile.h"
#include "pinyindata.h"
#include "pinyindata_p.h"
#include "pinyinencoder_p.h"
#include "shuangpinprofile.h"

namespace libime {

static const std::string emptyString;

fcitx::LogMessageBuilder &operator<<(fcitx::LogMessageBuilder &log,
                                     PinyinFuzzyFlags fuzzy) {
    log << fuzzy.toInteger();
    return log;
}

fcitx::LogMessageBuilder &operator<<(fcitx::LogMessageBuilder &log,
                                     PinyinInitial initial) {
    log << PinyinEncoder::initialToString(initial);
    return log;
}

fcitx::LogMessageBuilder &operator<<(fcitx::LogMessageBuilder &log,
                                     PinyinFinal final) {
    log << PinyinEncoder::finalToString(final);
    return log;
}

fcitx::LogMessageBuilder &operator<<(fcitx::LogMessageBuilder &log,
                                     PinyinSyllable syl) {
    log << syl.toString();
    return log;
}

template <typename L, typename R>
boost::bimap<L, R> makeBimap(auto &&list) {
    boost::bimap<L, R> b;
    b.left.insert(list.begin(), list.end());
    return b;
}

constexpr std::array initialMapArray =
    std::to_array<std::pair<PinyinInitial, std::string_view>>({
        {PinyinInitial::B, "b"},   {PinyinInitial::P, "p"},
        {PinyinInitial::M, "m"},   {PinyinInitial::F, "f"},
        {PinyinInitial::D, "d"},   {PinyinInitial::T, "t"},
        {PinyinInitial::N, "n"},   {PinyinInitial::L, "l"},
        {PinyinInitial::G, "g"},   {PinyinInitial::K, "k"},
        {PinyinInitial::H, "h"},   {PinyinInitial::J, "j"},
        {PinyinInitial::Q, "q"},   {PinyinInitial::X, "x"},
        {PinyinInitial::ZH, "zh"}, {PinyinInitial::CH, "ch"},
        {PinyinInitial::SH, "sh"}, {PinyinInitial::R, "r"},
        {PinyinInitial::Z, "z"},   {PinyinInitial::C, "c"},
        {PinyinInitial::S, "s"},   {PinyinInitial::Y, "y"},
        {PinyinInitial::W, "w"},   {PinyinInitial::Zero, ""},
    });

static const auto initialMap =
    makeBimap<PinyinInitial, std::string_view>(initialMapArray);

constexpr auto finalMapArray =
    std::to_array<std::pair<PinyinFinal, std::string_view>>({
        {PinyinFinal::A, "a"},        {PinyinFinal::AI, "ai"},
        {PinyinFinal::AN, "an"},      {PinyinFinal::ANG, "ang"},
        {PinyinFinal::AO, "ao"},      {PinyinFinal::E, "e"},
        {PinyinFinal::EI, "ei"},      {PinyinFinal::EN, "en"},
        {PinyinFinal::ENG, "eng"},    {PinyinFinal::ER, "er"},
        {PinyinFinal::O, "o"},        {PinyinFinal::ONG, "ong"},
        {PinyinFinal::OU, "ou"},      {PinyinFinal::I, "i"},
        {PinyinFinal::IA, "ia"},      {PinyinFinal::IE, "ie"},
        {PinyinFinal::IAO, "iao"},    {PinyinFinal::IU, "iu"},
        {PinyinFinal::IAN, "ian"},    {PinyinFinal::IN, "in"},
        {PinyinFinal::IANG, "iang"},  {PinyinFinal::ING, "ing"},
        {PinyinFinal::IONG, "iong"},  {PinyinFinal::U, "u"},
        {PinyinFinal::UA, "ua"},      {PinyinFinal::UO, "uo"},
        {PinyinFinal::UAI, "uai"},    {PinyinFinal::UI, "ui"},
        {PinyinFinal::UAN, "uan"},    {PinyinFinal::UN, "un"},
        {PinyinFinal::UANG, "uang"},  {PinyinFinal::V, "v"},
        {PinyinFinal::UE, "ue"},      {PinyinFinal::VE, "ve"},
        {PinyinFinal::NG, "ng"},      {PinyinFinal::Zero, ""},
        {PinyinFinal::Letter_A, "A"}, {PinyinFinal::Letter_B, "B"},
        {PinyinFinal::Letter_C, "C"}, {PinyinFinal::Letter_D, "D"},
        {PinyinFinal::Letter_E, "E"}, {PinyinFinal::Letter_F, "F"},
        {PinyinFinal::Letter_G, "G"}, {PinyinFinal::Letter_H, "H"},
        {PinyinFinal::Letter_I, "I"}, {PinyinFinal::Letter_J, "J"},
        {PinyinFinal::Letter_K, "K"}, {PinyinFinal::Letter_L, "L"},
        {PinyinFinal::Letter_M, "M"}, {PinyinFinal::Letter_N, "N"},
        {PinyinFinal::Letter_O, "O"}, {PinyinFinal::Letter_P, "P"},
        {PinyinFinal::Letter_Q, "Q"}, {PinyinFinal::Letter_R, "R"},
        {PinyinFinal::Letter_S, "S"}, {PinyinFinal::Letter_T, "T"},
        {PinyinFinal::Letter_U, "U"}, {PinyinFinal::Letter_V, "V"},
        {PinyinFinal::Letter_W, "W"}, {PinyinFinal::Letter_X, "X"},
        {PinyinFinal::Letter_Y, "Y"}, {PinyinFinal::Letter_Z, "Z"},
    });

static const auto finalMap =
    makeBimap<PinyinFinal, std::string_view>(finalMapArray);

static const int maxPinyinLength = 6;

struct LongestMatchResult {
    bool valid;
    std::string_view match;
    bool isCompletePinyin;
};

bool hasMatchInMap(const PinyinMap &map, std::string_view range,
                   PinyinFuzzyFlags flags) {
    auto iterPair = map.equal_range(range);
    if (iterPair.first != iterPair.second) {
        for (const auto &item :
             std::ranges::subrange(iterPair.first, iterPair.second)) {
            if (flags.test(item.flags())) {
                // do not consider m/n/r as complete pinyin
                return true;
            }
        }
    }
    return false;
}

template <typename Iter>
LongestMatchResult longestMatch(Iter iter, Iter end, PinyinFuzzyFlags flags,
                                const PinyinMap &map) {
    if ((*iter == 'i' || *iter == 'u' || *iter == 'v') &&
        !flags.testAny(PinyinFuzzyFlags{PinyinFuzzyFlag::Correction,
                                        PinyinFuzzyFlag::Letter})) {
        return {.valid = false,
                .match = std::string_view(&*iter, std::distance(iter, end)),
                .isCompletePinyin = false};
    }
    if (std::distance(iter, end) > maxPinyinLength) {
        end = iter + maxPinyinLength;
    }
    auto range = std::string_view(&*iter, std::distance(iter, end));
    for (; !range.empty(); range.remove_suffix(1)) {
        if (hasMatchInMap(map, range, flags)) {
            // do not consider m/n/r as complete pinyin
            return {.valid = true,
                    .match = range,
                    .isCompletePinyin =
                        (range != "m" && range != "n" && range != "r")};
        }
        if (range.size() <= 2) {
            auto iter = initialMap.right.find(range);
            if (iter != initialMap.right.end()) {
                return {
                    .valid = true, .match = range, .isCompletePinyin = false};
            }
        }
    }

    assert(range.empty());
    range = std::string_view(&*iter, 1);

    return {.valid = false, .match = range, .isCompletePinyin = false};
}

std::string PinyinSyllable::toString() const {
    return PinyinEncoder::initialToString(initial_) +
           PinyinEncoder::finalToString(final_);
}
SegmentGraph PinyinEncoder::parseUserPinyin(std::string userPinyin,
                                            PinyinFuzzyFlags flags) {
    return parseUserPinyin(std::move(userPinyin), nullptr, flags);
}

SegmentGraph
PinyinEncoder::parseUserPinyin(std::string userPinyin,
                               const PinyinCorrectionProfile *profile,
                               PinyinFuzzyFlags flags) {
    SegmentGraph result{std::move(userPinyin)};
    auto pinyin = result.data();
    const auto end = pinyin.end();

    if (!profile) {
        flags = flags.unset(PinyinFuzzyFlag::Correction);
    }
    std::vector<PinyinFuzzyFlags> flagsToTry = {flags};
    if (flags.test(PinyinFuzzyFlag::Correction)) {
        flagsToTry.push_back(flags.unset(PinyinFuzzyFlag::Correction));
    }
    if (flags.test(PinyinFuzzyFlag::AdvancedTypo)) {
        flagsToTry.push_back(flags.unset(PinyinFuzzyFlag::AdvancedTypo)
                                 .unset(PinyinFuzzyFlag::Correction));
    }

    const auto &pinyinMap = profile ? profile->pinyinMap() : getPinyinMapV2();

    std::priority_queue<size_t, std::vector<size_t>, std::greater<>> q;
    q.push(0);
    while (!q.empty()) {
        size_t top;
        do {
            top = q.top();
            q.pop();
        } while (!q.empty() && q.top() == top);
        if (top >= pinyin.size()) {
            continue;
        }
        auto iter = std::next(pinyin.begin(), top);
        if (*iter == '\'') {
            while (iter != pinyin.end() && *iter == '\'') {
                iter++;
            }
            auto next = std::distance(pinyin.begin(), iter);
            result.addNext(top, next);
            if (static_cast<size_t>(next) < pinyin.size()) {
                q.push(next);
            }
            continue;
        }
        if (fcitx::charutils::isupper(*iter)) {
            result.addNext(top, top + 1);
            q.push(top + 1);
            continue;
        }
        for (const auto fuzzyFlags : flagsToTry) {
            auto [valid, str, isCompletePinyin] =
                longestMatch(iter, end, fuzzyFlags, pinyinMap);

            // it's not complete a pinyin, no need to try
            if (!valid || !isCompletePinyin) {
                result.addNext(top, top + str.size());
                q.push(top + str.size());
            } else {
                // check fuzzy seg
                // pinyin may end with aegimnoruv(h)
                // and may start with abcdefghjklmnopqrstwxyz.
                // the intersection is aegmnor(h), while for m, it only 'm',
                // so don't consider it also, make sure current pinyin does
                // not end with a separator, other wise, jin'an may be
                // parsed into ji'n because, nextMatch is starts with "'".
                std::array<size_t, 2> nextSize;
                size_t nNextSize = 0;
                // Check if we can do fuzzy segement, e.g.
                // zhuni -> zhu ni
                if (str.size() > 1 && top + str.size() < pinyin.size() &&
                    pinyin[top + str.size()] != '\'' &&
                    (str.back() == 'a' || str.back() == 'e' ||
                     str.back() == 'g' || str.back() == 'n' ||
                     str.back() == 'o' || str.back() == 'r' ||
                     str.back() == 'h' ||
                     fuzzyFlags.test(PinyinFuzzyFlag::Correction)) &&
                    hasMatchInMap(pinyinMap, str.substr(0, str.size() - 1),
                                  fuzzyFlags)) {
                    // str[0:-1] is also a full pinyin, check next pinyin
                    auto nextMatch = longestMatch(iter + str.size(), end,
                                                  fuzzyFlags, pinyinMap);
                    auto nextMatchAlt = longestMatch(iter + str.size() - 1, end,
                                                     fuzzyFlags, pinyinMap);
                    auto matchSize = str.size() + nextMatch.match.size();
                    auto matchSizeAlt =
                        str.size() - 1 + nextMatchAlt.match.size();

                    // Compare the two ways to split at this boundary:
                    //   lhs: str + nextMatch (keep full str)
                    //   rhs: str[0:-1] + nextMatchAlt (shift last char to next)
                    // Both sides are kept when compare == compareAlt.
                    //
                    // Each tuple has three boolean fields compared in priority
                    // order:
                    // 1. valid: whether the following segment is a valid pinyin
                    //    or initial (rather than an invalid sequence such as
                    //    one starting with i/u/v). Checked first because
                    //    longestMatch consumes an entire invalid i/u/v run as
                    //    one segment.
                    // 2. lengthOk:
                    //    - lhs: matchSize >= matchSizeAlt, so lhs does not tie
                    //      when rhs covers strictly more characters (e.g.
                    //      "cheng|o" vs "chen|gong").
                    //    - rhs: matchSizeAlt > str.size(), so a split that only
                    //      re-segments inside str (e.g. "hua" -> "hu|a") is
                    //      left to Inner/InnerShort instead of boundary split.
                    // 3. isCompletePinyin: prefer a complete pinyin over a bare
                    //    initial (or m/n/r).
                    std::tuple<bool, bool, bool> compare(
                        nextMatch.valid, matchSize >= matchSizeAlt,
                        nextMatch.isCompletePinyin);
                    std::tuple<bool, bool, bool> compareAlt(
                        nextMatchAlt.valid, matchSizeAlt > str.size(),
                        nextMatchAlt.isCompletePinyin);

                    if (compare >= compareAlt) {
                        result.addNext(top, top + str.size());
                        q.push(top + str.size());
                        nextSize[nNextSize++] = str.size();
                    }
                    if (compare <= compareAlt) {
                        result.addNext(top, top + str.size() - 1);
                        q.push(top + str.size() - 1);
                        nextSize[nNextSize++] = str.size() - 1;
                    }
                } else {
                    result.addNext(top, top + str.size());
                    q.push(top + str.size());
                    nextSize[nNextSize++] = str.size();
                }

                for (size_t i = 0; i < nNextSize; i++) {
                    auto nextPinyin = str.substr(0, nextSize[i]);
                    if (nextPinyin == "din" || nextPinyin == "bon" ||
                        nextPinyin == "won") {
                        result.addNext(top, top + 2);
                        result.addNext(top + 2, top + 3);
                    } else if (nextPinyin == "bong" || nextPinyin == "wong") {
                        // Do a split like {b,w}o n g
                        result.addNext(top, top + 2);
                        result.addNext(top + 2, top + 4);
                        result.addNext(top + 2, top + 3);
                        // Skip top+3 -> top+4, in case g can have a better
                        q.push(top + 3);
                    } else if ((nextPinyin.size() >= 4 &&
                                fuzzyFlags.test(PinyinFuzzyFlag::Inner)) ||
                               (nextPinyin.size() == 3 &&
                                flags.test(PinyinFuzzyFlag::InnerShort))) {
                        const auto &innerSegments = getInnerSegmentV2();
                        auto iter = innerSegments.find(nextPinyin);
                        if (iter != innerSegments.end()) {
                            for (const auto &innerSeg : iter->second) {
                                result.addNext(top,
                                               top + innerSeg.first.size());
                                result.addNext(top + innerSeg.first.size(),
                                               top + nextSize[i]);
                            }
                        }
                    } else if (nextPinyin.size() == 2 &&
                               flags.test(PinyinFuzzyFlag::InnerShort) &&
                               nextPinyin == "ng") {
                        // Handle ng -> n'g, the condition is so simple so
                        // we don't make it go through the inner segment
                        // lookup.
                        result.addNext(top, top + 1);
                        result.addNext(top + 1, top + 2);
                    }
                }
            }
        }
    }
    return result;
}

SegmentGraph PinyinEncoder::parseUserShuangpin(std::string userPinyin,
                                               const ShuangpinProfile &sp,
                                               PinyinFuzzyFlags flags) {
    flags = flags.unset(PinyinFuzzyFlag::AdvancedTypo);
    SegmentGraph result{std::move(userPinyin)};
    auto pinyin = result.data();

    // assume user always type valid shuangpin first, if not keep one.
    size_t i = 0;

    const auto &table = sp.table();
    while (i < pinyin.size()) {
        auto start = i;
        while (i < pinyin.size() && pinyin[i] == '\'') {
            i++;
        }
        if (start != i) {
            result.addNext(start, i);
            continue;
        }
        auto initial = pinyin[i];
        if (fcitx::charutils::isupper(initial)) {
            result.addNext(i, i + 1);
            i = i + 1;
            continue;
        }
        char final = '\0';
        if (i + 1 < pinyin.size() && pinyin[i + 1] != '\'') {
            final = pinyin[i + 1];
        }

        std::string match{initial};
        if (final) {
            match.push_back(final);
        }

        auto longestMatchInTable = [flags](decltype(table) t,
                                           const std::string &v) {
            auto py = v;
            while (!py.empty()) {
                auto iter = t.find(py);
                if (iter != t.end()) {
                    for (const auto &p : iter->second) {
                        if (flags.test(p.second)) {
                            return iter;
                        }
                    }
                }
                py.pop_back();
            }
            return t.end();
        };

        auto iter = longestMatchInTable(table, match);
        if (iter != table.end()) {
            result.addNext(i, i + iter->first.size());
            i = i + iter->first.size();
        } else {
            result.addNext(i, i + 1);
            i = i + 1;
        }
    }

    if (pinyin.size() >= 4 && flags.test(PinyinFuzzyFlag::PartialSp)) {
        size_t i = 0;
        while (i < pinyin.size()) {
            size_t start = i;
            while (i < pinyin.size() && pinyin[i] == '\'') {
                i++;
            }
            // This is already handled above.
            if (start != i) {
                continue;
            }
            if (!result.ensureNode(i).isChild(&result.ensureNode(i + 1))) {
                result.addNext(i, i + 1);
            }
            i = i + 1;
        }
    }

    return result;
}

std::vector<char> PinyinEncoder::encodeFullPinyin(std::string_view pinyin) {
    return encodeFullPinyinWithFlags(pinyin, PinyinFuzzyFlag::None);
}

std::vector<char>
PinyinEncoder::encodeFullPinyinWithFlags(std::string_view pinyin,
                                         PinyinFuzzyFlags flags) {
    std::vector<std::string> pinyins = fcitx::stringutils::split(pinyin, "'");
    std::vector<char> result;
    result.resize(pinyins.size() * 2);
    int idx = 0;
    for (const auto &singlePinyin : pinyins) {
        const auto &map = getPinyinMapV2();
        auto [begin, end] = map.equal_range(singlePinyin);
        if (begin == end) {
            throw std::invalid_argument("invalid full pinyin: " +
                                        std::string{pinyin});
        }

        auto pred = [&flags](const PinyinEntry &entry) {
            return flags.test(entry.flags());
        };
        begin = std::find_if(begin, end, pred);
        if (begin == end) {
            throw std::invalid_argument("invalid full pinyin: " +
                                        std::string{pinyin});
        }

        auto iter = begin;
        begin = std::next(begin);
        if (!std::none_of(begin, end, pred)) {
            throw std::invalid_argument("invalid full pinyin: " +
                                        std::string{pinyin});
        }

        result[idx++] = static_cast<char>(iter->initial());
        result[idx++] = static_cast<char>(iter->final());
    }

    return result;
}

std::vector<char> PinyinEncoder::encodeOneUserPinyin(std::string pinyin) {
    if (pinyin.empty()) {
        return {};
    }
    auto graph = parseUserPinyin(std::move(pinyin), PinyinFuzzyFlag::None);
    std::vector<char> result;
    const SegmentGraphNode *node = &graph.start();
    while (const auto *next = node->firstNext()) {
        const auto *prev = node;
        node = next;
        auto seg = graph.segment(*prev, *node);
        if (seg.empty() || seg[0] == '\'') {
            continue;
        }
        auto syls = stringToSyllables(seg, PinyinFuzzyFlag::None);
        if (syls.empty()) {
            return {};
        }
        result.push_back(static_cast<char>(syls[0].first));
        result.push_back(static_cast<char>(syls[0].second[0].first));
    }
    return result;
}

bool PinyinEncoder::isValidUserPinyin(const char *data, size_t size) {
    if (size % 2 != 0) {
        return false;
    }

    for (size_t i = 0; i < size / 2; i++) {
        if (!PinyinEncoder::isValidInitial(data[i * 2])) {
            return false;
        }
    }
    return true;
}

std::string PinyinEncoder::decodeFullPinyin(const char *data, size_t size) {
    if (size % 2 != 0) {
        throw std::invalid_argument("invalid pinyin key");
    }
    std::string result;
    for (size_t i = 0, e = size / 2; i < e; i++) {
        if (i) {
            result += '\'';
        }
        result += initialToString(static_cast<PinyinInitial>(data[i * 2]));
        result += finalToString(static_cast<PinyinFinal>(data[(i * 2) + 1]));
    }
    return result;
}

const std::string &PinyinEncoder::initialToString(PinyinInitial initial) {
    const static std::array<std::string, lastInitial - firstInitial + 1> s =
        []() {
            std::array<std::string, lastInitial - firstInitial + 1> s;
            for (const auto &initialValue : initialMapArray) {
                s[static_cast<char>(initialValue.first) - firstInitial] =
                    initialValue.second;
            }
            return s;
        }();
    auto c = static_cast<char>(initial);
    if (c >= firstInitial && c <= lastInitial) {
        return s[c - firstInitial];
    }
    return emptyString;
}

PinyinInitial PinyinEncoder::stringToInitial(const std::string &str) {
    auto iter = initialMap.right.find(str);
    if (iter != initialMap.right.end()) {
        return iter->second;
    }
    return PinyinInitial::Invalid;
}

const std::string &PinyinEncoder::finalToString(PinyinFinal final) {
    const static std::array<std::string, lastLetter - firstFinal + 1> s = []() {
        std::array<std::string, lastLetter - firstFinal + 1> s;
        for (const auto &finalValue : finalMapArray) {
            s[static_cast<char>(finalValue.first) - firstFinal] =
                finalValue.second;
        }
        return s;
    }();
    auto c = static_cast<char>(final);
    if (c >= firstFinal && c <= lastLetter) {
        return s[c - firstFinal];
    }
    return emptyString;
}

PinyinFinal PinyinEncoder::stringToFinal(const std::string &str) {
    auto iter = finalMap.right.find(str);
    if (iter != finalMap.right.end()) {
        return iter->second;
    }
    return PinyinFinal::Invalid;
}

bool PinyinEncoder::isValidInitialFinal(PinyinInitial initial,
                                        PinyinFinal final) {
    if (initial != PinyinInitial::Invalid && final != PinyinFinal::Invalid) {
        int16_t encode =
            ((static_cast<int16_t>(initial) - PinyinEncoder::firstInitial) *
             (PinyinEncoder::lastLetter - PinyinEncoder::firstFinal + 1)) +
            (static_cast<int16_t>(final) - PinyinEncoder::firstFinal);
        const auto &a = validInitialFinal;
        return encode < static_cast<int>(a.size()) && a[encode];
    }
    return false;
}

std::string PinyinEncoder::initialFinalToPinyinString(PinyinInitial initial,
                                                      PinyinFinal final) {
    std::string result = initialToString(initial);
    std::string finalString;
    switch (final) {
    case PinyinFinal::VE:
    case PinyinFinal::V:
        if (initial == PinyinInitial::N || initial == PinyinInitial::L) {
            if (final == PinyinFinal::VE) {
                finalString = "üe";
            } else {
                finalString = "ü";
            }
            break;
        }
        // FALLTHROUGH
    default:
        finalString = finalToString(final);
        break;
    }
    result.append(finalString);
    return result;
}

namespace {

template <typename FuzzyValue, typename Adjuster>
void getFuzzy(FuzzyPinyinSyllables<FuzzyValue> &syls, PinyinSyllable syl,
              PinyinFuzzyFlags flags, bool isSp, const Adjuster &adjuster) {
    // ng/gn is already handled by table
    boost::container::static_vector<std::tuple<PinyinInitial, PinyinFuzzyFlags>,
                                    2>
        initials{{syl.initial(), PinyinFuzzyFlag::None}};
    boost::container::static_vector<std::tuple<PinyinFinal, PinyinFuzzyFlags>,
                                    10>
        finals{{syl.final(), PinyinFuzzyFlag::None}};

    // for full pinyin {s,z,c} we also want them to match {sh,zh,ch}
    if (syl.final() == PinyinFinal::Invalid && !isSp) {
        if (syl.initial() == PinyinInitial::C) {
            flags |= PinyinFuzzyFlag::C_CH;
        }
        if (syl.initial() == PinyinInitial::Z) {
            flags |= PinyinFuzzyFlag::Z_ZH;
        }
        if (syl.initial() == PinyinInitial::S) {
            flags |= PinyinFuzzyFlag::S_SH;
        }
    }

    const static std::vector<
        std::tuple<PinyinInitial, PinyinInitial, PinyinFuzzyFlag>>
        initialFuzzies = {
            {PinyinInitial::C, PinyinInitial::CH, PinyinFuzzyFlag::C_CH},
            {PinyinInitial::S, PinyinInitial::SH, PinyinFuzzyFlag::S_SH},
            {PinyinInitial::Z, PinyinInitial::ZH, PinyinFuzzyFlag::Z_ZH},
            {PinyinInitial::F, PinyinInitial::H, PinyinFuzzyFlag::F_H},
            {PinyinInitial::L, PinyinInitial::N, PinyinFuzzyFlag::L_N},
            {PinyinInitial::L, PinyinInitial::R, PinyinFuzzyFlag::L_R},
    };

    for (const auto &initialFuzzy : initialFuzzies) {
        if ((syl.initial() == std::get<0>(initialFuzzy) ||
             syl.initial() == std::get<1>(initialFuzzy)) &&
            flags.test(std::get<2>(initialFuzzy))) {
            initials.emplace_back((syl.initial() == std::get<0>(initialFuzzy)
                                       ? std::get<1>(initialFuzzy)
                                       : std::get<0>(initialFuzzy)),
                                  std::get<2>(initialFuzzy));
            break;
        }
    }

    const static std::vector<
        std::tuple<PinyinFinal, PinyinFinal, PinyinFuzzyFlag>>
        finalFuzzies = {
            {PinyinFinal::V, PinyinFinal::U, PinyinFuzzyFlag::V_U},
            {PinyinFinal::AN, PinyinFinal::ANG, PinyinFuzzyFlag::AN_ANG},
            {PinyinFinal::EN, PinyinFinal::ENG, PinyinFuzzyFlag::EN_ENG},
            {PinyinFinal::IAN, PinyinFinal::IANG, PinyinFuzzyFlag::IAN_IANG},
            {PinyinFinal::IN, PinyinFinal::ING, PinyinFuzzyFlag::IN_ING},
            {PinyinFinal::U, PinyinFinal::OU, PinyinFuzzyFlag::U_OU},
            {PinyinFinal::UAN, PinyinFinal::UANG, PinyinFuzzyFlag::UAN_UANG},
            {PinyinFinal::VE, PinyinFinal::UE, PinyinFuzzyFlag::VE_UE},
    };

    for (const auto &finalFuzzy : finalFuzzies) {
        if ((syl.final() == std::get<0>(finalFuzzy) ||
             syl.final() == std::get<1>(finalFuzzy)) &&
            flags.test(std::get<2>(finalFuzzy))) {
            finals.emplace_back((syl.final() == std::get<0>(finalFuzzy)
                                     ? std::get<1>(finalFuzzy)
                                     : std::get<0>(finalFuzzy)),
                                std::get<2>(finalFuzzy));
            break;
        }
    }

    // "aeo"

    const static std::vector<std::tuple<PinyinFinal, PinyinFinal>>
        partialFinals = {
            {PinyinFinal::A, PinyinFinal::AN},
            {PinyinFinal::A, PinyinFinal::ANG},
            {PinyinFinal::A, PinyinFinal::AI},
            {PinyinFinal::A, PinyinFinal::AO},
            {PinyinFinal::E, PinyinFinal::EI},
            {PinyinFinal::E, PinyinFinal::EN},
            {PinyinFinal::E, PinyinFinal::ENG},
            {PinyinFinal::E, PinyinFinal::ER},
            {PinyinFinal::O, PinyinFinal::OU},
            {PinyinFinal::O, PinyinFinal::ONG},
    };
    if (initials.size() == 1 &&
        std::get<0>(initials[0]) == PinyinInitial::Zero &&
        flags.test(PinyinFuzzyFlag::PartialFinal)) {
        for (const auto &partialFinal : partialFinals) {
            if (syl.final() == std::get<0>(partialFinal)) {
                finals.emplace_back(std::get<1>(partialFinal),
                                    PinyinFuzzyFlag::PartialFinal);
            }
        }
    }

    for (size_t i = 0; i < initials.size(); i++) {
        for (size_t j = 0; j < finals.size(); j++) {
            auto initial = std::get<0>(initials[i]);
            auto final = std::get<0>(finals[j]);
            auto flags = std::get<1>(initials[i]) | std::get<1>(finals[j]);
            if ((i == 0 && j == 0) || final == PinyinFinal::Invalid ||
                PinyinEncoder::isValidInitialFinal(initial, final)) {
                auto iter = std::find_if(
                    syls.begin(), syls.end(),
                    [initial](const auto &p) { return p.first == initial; });
                if (iter == syls.end()) {
                    syls.emplace_back(std::piecewise_construct,
                                      std::forward_as_tuple(initial),
                                      std::forward_as_tuple());
                    iter = std::prev(syls.end());
                }
                auto &finals = iter->second;
                if (std::find_if(finals.begin(), finals.end(),
                                 [final](auto &p) {
                                     return p.first == final;
                                 }) == finals.end()) {
                    finals.emplace_back(final, adjuster(flags));
                }
            }
        }
    }
}

template <typename FuzzyValue, typename Adjuster>
FuzzyPinyinSyllables<FuzzyValue>
stringToSyllablesImpl(std::string_view pinyinView, const PinyinMap &map,
                      PinyinFuzzyFlags flags, const Adjuster &adjuster) {
    FuzzyPinyinSyllables<FuzzyValue> result;
    std::string pinyin(pinyinView);
    // we only want {M,N,R}/Invalid instead of {M,N,R}/Zero, so we could get
    // match for everything.
    if (pinyin != "m" && pinyin != "n" && pinyin != "r") {
        auto iterPair = map.equal_range(pinyin);
        for (const auto &item :
             std::ranges::subrange(iterPair.first, iterPair.second)) {
            if (flags.test(item.flags())) {
                getFuzzy(result, {item.initial(), item.final()}, flags,
                         /*isSp=*/false,
                         [&adjuster, &item](PinyinFuzzyFlags flags) {
                             return adjuster(item.flags() | flags);
                         });
            }
        }
    }

    auto iter = initialMap.right.find(pinyin);
    if (initialMap.right.end() != iter) {
        getFuzzy(result, {iter->second, PinyinFinal::Invalid}, flags,
                 /*isSp=*/false, adjuster);
    }

    if (pinyin.size() == 1 && fcitx::charutils::islower(pinyin[0]) &&
        flags.test(PinyinFuzzyFlag::Letter)) {
        getFuzzy(result,
                 {PinyinInitial::Zero, PinyinEncoder::letterToFinal(pinyin[0])},
                 flags,
                 /*isSp=*/false, [&adjuster](PinyinFuzzyFlags flags) {
                     return adjuster(flags | PinyinFuzzyFlag::Letter);
                 });
    }

    if (result.empty()) {
        result.emplace_back(
            std::piecewise_construct,
            std::forward_as_tuple(PinyinInitial::Invalid),
            std::forward_as_tuple(
                1, std::make_pair(PinyinFinal::Invalid,
                                  adjuster(PinyinFuzzyFlag::None))));
    }

#if 0
    else {
        // replace invalid
        for (auto &p : result) {
            if (p.second.size() == 1 && p.second[0] == PinyinFinal::Invalid) {
                p.second.clear();
                for (char test = PinyinEncoder::firstFinal;
                     test <= PinyinEncoder::lastFinal; test++) {
                    auto final = static_cast<PinyinFinal>(test);
                    if (PinyinEncoder::isValidInitialFinal(p.first, final)) {
                        p.second.push_back(final);
                    }
                }
            }
        }
    }
#endif

    return result;
}

} // namespace

MatchedPinyinSyllables
PinyinEncoder::stringToSyllables(std::string_view pinyinView,
                                 PinyinFuzzyFlags flags) {
    auto adjuster = [](const PinyinFuzzyFlags &flags) {
        return flags != PinyinFuzzyFlag::None;
    };
    return stringToSyllablesImpl<bool>(pinyinView, getPinyinMapV2(), flags,
                                       adjuster);
}

MatchedPinyinSyllablesWithFuzzyFlags
PinyinEncoder::stringToSyllablesWithFuzzyFlags(
    std::string_view pinyinView, const PinyinCorrectionProfile *profile,
    PinyinFuzzyFlags flags) {
    auto identity = [](const PinyinFuzzyFlags &flags) { return flags; };
    return stringToSyllablesImpl<PinyinFuzzyFlags>(
        pinyinView, profile ? profile->pinyinMap() : getPinyinMapV2(), flags,
        identity);
}

namespace {

template <typename FuzzyValue, typename Adjuster>
FuzzyPinyinSyllables<FuzzyValue>
shuangpinToSyllablesImpl(std::string_view pinyinView,
                         const ShuangpinProfile &sp, PinyinFuzzyFlags flags,
                         const Adjuster &adjuster) {
    assert(pinyinView.size() <= 2);
    std::string pinyin(pinyinView);

    const auto &table = sp.table();
    auto iter = table.find(pinyin);

    // Don't match partial final if our shuangpin is full size.
    if (pinyinView.size() > 1) {
        // This option is somewhat meaningless in full Shuangpin.
        flags = flags.unset(PinyinFuzzyFlag::PartialFinal);
    }

    FuzzyPinyinSyllables<FuzzyValue> result;
    if (iter != table.end()) {
        for (const auto &p : iter->second) {
            if (flags.test(p.second)) {
                getFuzzy(result, {p.first.initial(), p.first.final()}, flags,
                         /*isSp=*/true,
                         [base = p.second, &adjuster](PinyinFuzzyFlags flags) {
                             return adjuster(flags | base);
                         });
            }
        }
    }

    if (pinyin.length() == 1 && ((fcitx::charutils::islower(pinyin[0]) &&
                                  flags.test(PinyinFuzzyFlag::Letter)) ||
                                 fcitx::charutils::isupper(pinyin[0]))) {
        bool isLower = fcitx::charutils::islower(pinyin[0]);
        getFuzzy(result,
                 {PinyinInitial::Zero, PinyinEncoder::letterToFinal(pinyin[0])},
                 flags,
                 /*isSp=*/true, [&adjuster, isLower](PinyinFuzzyFlags flags) {
                     if (isLower) {
                         flags |= PinyinFuzzyFlag::Letter;
                     }
                     return adjuster(flags);
                 });
    }

    if (result.empty()) {
        result.emplace_back(
            std::piecewise_construct,
            std::forward_as_tuple(PinyinInitial::Invalid),
            std::forward_as_tuple(
                1, std::make_pair(PinyinFinal::Invalid,
                                  adjuster(PinyinFuzzyFlag::None))));
    }

    return result;
}

} // namespace

MatchedPinyinSyllables
PinyinEncoder::shuangpinToSyllables(std::string_view pinyinView,
                                    const ShuangpinProfile &sp,
                                    PinyinFuzzyFlags flags) {
    auto adjuster = [](const PinyinFuzzyFlags &flags) {
        return flags != PinyinFuzzyFlag::None;
    };
    return shuangpinToSyllablesImpl<bool>(pinyinView, sp, flags, adjuster);
}

MatchedPinyinSyllablesWithFuzzyFlags
PinyinEncoder::shuangpinToSyllablesWithFuzzyFlags(std::string_view pinyinView,
                                                  const ShuangpinProfile &sp,
                                                  PinyinFuzzyFlags flags) {
    auto identity = [](const PinyinFuzzyFlags &flags) { return flags; };
    return shuangpinToSyllablesImpl<PinyinFuzzyFlags>(pinyinView, sp, flags,
                                                      identity);
}

std::string
PinyinEncoder::shuangpinToPinyin(std::string_view pinyinView,
                                 const libime::ShuangpinProfile &sp) {
    assert(pinyinView.size() <= 2);
    auto syls = shuangpinToSyllables(pinyinView, sp, PinyinFuzzyFlag::None);
    if (!syls.empty() && !syls[0].second.empty() && !syls[0].second[0].second) {
        auto initial = syls[0].first;
        auto final = syls[0].second[0].first;
        return initialToString(initial) + finalToString(final);
    }
    return "";
}

bool PinyinEncoder::isFinalLetter(PinyinFinal final) {
    return final >= PinyinFinal::Letter_A && final <= PinyinFinal::Letter_Z;
}

PinyinFinal PinyinEncoder::letterToFinal(char c) {
    if (c >= 'a' && c <= 'z') {
        return static_cast<PinyinFinal>(
            static_cast<char>(PinyinFinal::Letter_A) + (c - 'a'));
    }
    if (c >= 'A' && c <= 'Z') {
        return static_cast<PinyinFinal>(
            static_cast<char>(PinyinFinal::Letter_A) + (c - 'A'));
    }
    return PinyinFinal::Invalid;
}

namespace {

// Prune >=2 corrections within a single syllable once cumulative log10 penalty
// drops below -3.0 (still allowing single-key corrections at any distance and
// multi-key soft touch corrections).
constexpr float kSyllableMultiCorrectionCostLimit = -3.0F;
constexpr size_t kMaxCorrectionsPerSyllable = 2;

float nonCorrectionFuzzyCost(PinyinFuzzyFlags flags) {
    flags = flags.unset(PinyinFuzzyFlag::Correction);
    size_t factor = 0;
    if (flags.test(PinyinFuzzyFlag::AdvancedTypo)) {
        flags = flags.unset(PinyinFuzzyFlag::AdvancedTypo);
        factor += PINYIN_ADVACNED_TYPO_FUZZY_FACTOR;
    }
    if (flags != PinyinFuzzyFlag::None) {
        factor += 1;
    }
    return static_cast<float>(factor) * PINYIN_FUZZY_COST;
}

bool isBetterWeightedFuzzy(const WeightedPinyinFuzzy &lhs,
                           const WeightedPinyinFuzzy &rhs) {
    if (lhs.isCorrection != rhs.isCorrection) {
        return !lhs.isCorrection;
    }
    const float lhsScore =
        nonCorrectionFuzzyCost(lhs.flags) + lhs.correctionCost;
    const float rhsScore =
        nonCorrectionFuzzyCost(rhs.flags) + rhs.correctionCost;
    return lhsScore > rhsScore;
}

void mergeWeightedFuzzy(MatchedWeightedPinyinSyllables &syls,
                        PinyinSyllable syl, PinyinFuzzyFlags flags, bool isSp,
                        PinyinFuzzyFlags baseFlags, float correctionCost,
                        bool isCorrection) {
    MatchedWeightedPinyinSyllables expanded;
    getFuzzy(expanded, syl, flags, isSp,
             [baseFlags, correctionCost, isCorrection](PinyinFuzzyFlags f) {
                 return WeightedPinyinFuzzy{
                     .flags = f | baseFlags,
                     .correctionCost = correctionCost,
                     .isCorrection = isCorrection,
                 };
             });
    for (const auto &[initial, finals] : expanded) {
        auto iter = std::ranges::find_if(
            syls, [initial](const auto &p) { return p.first == initial; });
        if (iter == syls.end()) {
            syls.emplace_back(initial, finals);
            continue;
        }
        auto &destFinals = iter->second;
        for (const auto &[final, value] : finals) {
            auto fIter =
                std::ranges::find_if(destFinals, [final](const auto &p) {
                    return p.first == final;
                });
            if (fIter == destFinals.end()) {
                destFinals.emplace_back(final, value);
            } else if (isBetterWeightedFuzzy(value, fIter->second)) {
                fIter->second = value;
            }
        }
    }
}

class PinyinPrefixTrie {
public:
    struct Node {
        std::array<int16_t, 26> children;
        std::vector<PinyinEntry> entries;
        PinyinInitial bareInitial = PinyinInitial::Invalid;

        Node() { children.fill(-1); }
    };

    PinyinPrefixTrie() {
        nodes_.emplace_back();
        for (const auto &entry : getPinyinMapV2()) {
            const auto &py = entry.pinyin();
            if (py.empty()) {
                continue;
            }
            // Exclude {M,N,R}/Zero so syllable matching resolves m/n/r via
            // bareInitial ({M,N,R}/Invalid) instead.
            if (py == "m" || py == "n" || py == "r") {
                continue;
            }
            bool allLower = true;
            for (char c : py) {
                if (!fcitx::charutils::islower(c)) {
                    allLower = false;
                    break;
                }
            }
            if (!allLower) {
                continue;
            }
            int16_t idx = ensurePath(py);
            nodes_[idx].entries.push_back(entry);
        }
        for (const auto &[initial, str] : initialMapArray) {
            if (str.empty()) {
                continue;
            }
            int16_t idx = ensurePath(str);
            nodes_[idx].bareInitial = initial;
        }
    }

    template <typename Visitor>
    void traversePrefix(std::span<const NormalizedKeyInput> keys,
                        bool allowCorrection, const Visitor &visitor) const {
        if (keys.empty()) {
            return;
        }
        const size_t limit = std::min<size_t>(keys.size(), maxPinyinLength);
        auto dfs = [&](auto &self, int16_t nodeIdx, size_t depth, float accCost,
                       size_t corrCount) -> void {
            if (depth > 0) {
                visitor(depth, nodes_[nodeIdx], accCost, corrCount > 0);
            }
            if (depth == limit) {
                return;
            }
            const auto &node = nodes_[nodeIdx];
            for (const auto &cand : keys[depth].candidates()) {
                if (!fcitx::charutils::islower(cand.key)) {
                    continue;
                }
                const int16_t nextIdx = node.children[cand.key - 'a'];
                if (nextIdx < 0) {
                    continue;
                }
                const bool isStepCorr = cand.cost < 0.0F;
                if (isStepCorr && !allowCorrection) {
                    continue;
                }
                const size_t nextCorr = corrCount + (isStepCorr ? 1 : 0);
                const float nextCost = accCost + cand.cost;
                if (nextCorr > kMaxCorrectionsPerSyllable) {
                    continue;
                }
                if (nextCorr >= 2 &&
                    nextCost < kSyllableMultiCorrectionCostLimit) {
                    continue;
                }
                self(self, nextIdx, depth + 1, nextCost, nextCorr);
            }
        };
        dfs(dfs, 0, 0, 0.0F, 0);
    }

    template <typename Visitor>
    void traverseExactLength(std::span<const NormalizedKeyInput> keys,
                             bool allowCorrection,
                             const Visitor &visitor) const {
        if (keys.empty() || keys.size() > maxPinyinLength) {
            return;
        }
        const size_t targetLen = keys.size();
        auto dfs = [&](auto &self, int16_t nodeIdx, size_t depth, float accCost,
                       size_t corrCount) -> void {
            if (depth == targetLen) {
                visitor(nodes_[nodeIdx], accCost, corrCount > 0);
                return;
            }
            const auto &node = nodes_[nodeIdx];
            for (const auto &cand : keys[depth].candidates()) {
                if (!fcitx::charutils::islower(cand.key)) {
                    continue;
                }
                const int16_t nextIdx = node.children[cand.key - 'a'];
                if (nextIdx < 0) {
                    continue;
                }
                const bool isStepCorr = cand.cost < 0.0F;
                if (isStepCorr && !allowCorrection) {
                    continue;
                }
                const size_t nextCorr = corrCount + (isStepCorr ? 1 : 0);
                const float nextCost = accCost + cand.cost;
                if (nextCorr > kMaxCorrectionsPerSyllable) {
                    continue;
                }
                if (nextCorr >= 2 &&
                    nextCost < kSyllableMultiCorrectionCostLimit) {
                    continue;
                }
                self(self, nextIdx, depth + 1, nextCost, nextCorr);
            }
        };
        dfs(dfs, 0, 0, 0.0F, 0);
    }

private:
    int16_t ensurePath(std::string_view s) {
        int16_t cur = 0;
        for (char c : s) {
            assert(fcitx::charutils::islower(c));
            int idx = c - 'a';
            if (nodes_[cur].children[idx] < 0) {
                nodes_[cur].children[idx] = static_cast<int16_t>(nodes_.size());
                nodes_.emplace_back();
            }
            cur = nodes_[cur].children[idx];
        }
        return cur;
    }

    std::vector<Node> nodes_;
};

const PinyinPrefixTrie &getPinyinPrefixTrie() {
    static const PinyinPrefixTrie trie;
    return trie;
}

bool nodeHasCompleteEntry(const PinyinPrefixTrie::Node &node,
                          PinyinFuzzyFlags flags) {
    for (const auto &entry : node.entries) {
        if (flags.test(entry.flags())) {
            return true;
        }
    }
    return false;
}

bool hasWeightedMapMatch(std::span<const NormalizedKeyInput> keys,
                         PinyinFuzzyFlags flags) {
    if (keys.empty() || keys.size() > maxPinyinLength) {
        return false;
    }
    bool found = false;
    const auto &trie = getPinyinPrefixTrie();
    trie.traverseExactLength(
        keys, flags.test(PinyinFuzzyFlag::Correction),
        [&](const PinyinPrefixTrie::Node &node, float, bool isCorrection) {
            if (found) {
                return;
            }
            if (nodeHasCompleteEntry(node, flags)) {
                found = true;
            } else if (!isCorrection &&
                       (node.bareInitial == PinyinInitial::M ||
                        node.bareInitial == PinyinInitial::N ||
                        node.bareInitial == PinyinInitial::R)) {
                // Match legacy hasMatchInMap() for m/n/r so trailing-char
                // fallback allows splits like "nge" -> "n"|"ge" and "ngan" ->
                // "n"|"gan".
                found = true;
            }
        });
    return found;
}

struct WeightedLongestMatchResult {
    bool valid = false;
    size_t length = 0;
    bool isCompletePinyin = false;
};

WeightedLongestMatchResult
weightedLongestMatch(std::span<const NormalizedKeyInput> keys,
                     PinyinFuzzyFlags flags) {
    if (keys.empty()) {
        return {.valid = false, .length = 0, .isCompletePinyin = false};
    }
    const bool allowCorrection = flags.test(PinyinFuzzyFlag::Correction);
    if (!flags.testAny(PinyinFuzzyFlags{PinyinFuzzyFlag::Correction,
                                        PinyinFuzzyFlag::Letter})) {
        bool hasAnyZeroCost = false;
        bool allIuv = true;
        for (const auto &cand : keys[0].candidates()) {
            if (cand.cost == 0.0F) {
                hasAnyZeroCost = true;
                if (cand.key != 'i' && cand.key != 'u' && cand.key != 'v') {
                    allIuv = false;
                    break;
                }
            }
        }
        if (hasAnyZeroCost && allIuv) {
            return {.valid = false,
                    .length = keys.size(),
                    .isCompletePinyin = false};
        }
    }

    const size_t maxLen = std::min<size_t>(keys.size(), maxPinyinLength);
    std::array<bool, maxPinyinLength + 1> hasComplete{};
    std::array<bool, maxPinyinLength + 1> hasIncomplete{};

    const auto &trie = getPinyinPrefixTrie();
    trie.traversePrefix(keys.subspan(0, maxLen), allowCorrection,
                        [&](size_t depth, const PinyinPrefixTrie::Node &node,
                            float, bool isCorrection) {
                            if (nodeHasCompleteEntry(node, flags)) {
                                hasComplete[depth] = true;
                            }
                            if (!isCorrection &&
                                node.bareInitial != PinyinInitial::Invalid) {
                                hasIncomplete[depth] = true;
                            }
                        });

    for (size_t len = maxLen; len >= 1; --len) {
        if (hasComplete[len]) {
            return {.valid = true, .length = len, .isCompletePinyin = true};
        }
        if (hasIncomplete[len]) {
            return {.valid = true, .length = len, .isCompletePinyin = false};
        }
    }

    return {.valid = false, .length = 1, .isCompletePinyin = false};
}

bool shuangpinHasMatch(std::span<const NormalizedKeyInput> keys,
                       const ShuangpinProfile &sp, PinyinFuzzyFlags flags) {
    if (keys.empty() || keys.size() > 2) {
        return false;
    }
    const auto &table = sp.table();
    const bool allowCorrection = flags.test(PinyinFuzzyFlag::Correction);
    if (keys.size() == 1) {
        for (const auto &c0 : keys[0].candidates()) {
            if (c0.cost < 0.0F) {
                continue;
            }
            std::string k(1, c0.key);
            if (auto iter = table.find(k); iter != table.end()) {
                for (const auto &p : iter->second) {
                    if (!p.second.test(PinyinFuzzyFlag::Correction) &&
                        flags.test(p.second)) {
                        return true;
                    }
                }
            }
        }
        return false;
    }

    for (const auto &c0 : keys[0].candidates()) {
        const bool corr0 = c0.cost < 0.0F;
        if (corr0 && !allowCorrection) {
            continue;
        }
        for (const auto &c1 : keys[1].candidates()) {
            const bool corr1 = c1.cost < 0.0F;
            if (corr1 && !allowCorrection) {
                continue;
            }
            const size_t corrCount = (corr0 ? 1 : 0) + (corr1 ? 1 : 0);
            const float accCost = c0.cost + c1.cost;
            if (corrCount >= 2 && accCost < kSyllableMultiCorrectionCostLimit) {
                continue;
            }
            std::string k;
            k.push_back(c0.key);
            k.push_back(c1.key);
            auto iter = table.find(k);
            if (iter == table.end()) {
                continue;
            }
            for (const auto &p : iter->second) {
                if (!p.second.test(PinyinFuzzyFlag::Correction) &&
                    flags.test(p.second)) {
                    return true;
                }
            }
        }
    }
    return false;
}

} // namespace

NormalizedKeyInput::NormalizedKeyInput(char primary,
                                       std::span<const PinyinKeyCandidate> raw,
                                       float penaltyScale)
    : primary_(primary) {
    const float scale = (penaltyScale > 0.0F && std::isfinite(penaltyScale))
                            ? penaltyScale
                            : 1.0F;

    boost::container::small_vector<PinyinKeyCandidate, 8> cleaned;
    cleaned.reserve(raw.size());
    for (const auto &cand : raw) {
        if (cand.key == '\0' || !(cand.weight > 0.0F) ||
            !std::isfinite(cand.weight)) {
            continue;
        }
        const char key = fcitx::charutils::tolower(cand.key);
        auto iter = std::ranges::find_if(
            cleaned, [key](const auto &item) { return item.key == key; });
        if (iter == cleaned.end()) {
            cleaned.push_back(PinyinKeyCandidate{key, cand.weight});
        } else if (cand.weight > iter->weight) {
            iter->weight = cand.weight;
        }
    }

    if (cleaned.empty()) {
        if (primary_ != '\0' && primary_ != '\'') {
            const char k = fcitx::charutils::isupper(primary_)
                               ? primary_
                               : fcitx::charutils::tolower(primary_);
            candidates_.push_back(NormalizedKeyCandidate{k, 0.0F});
        }
        return;
    }

    float maxWeight = 0.0F;
    for (const auto &cand : cleaned) {
        maxWeight = std::max(maxWeight, cand.weight);
    }

    candidates_.reserve(cleaned.size());
    const double maxLog10 = std::log10(static_cast<double>(maxWeight));
    for (const auto &cand : cleaned) {
        const double ratio =
            static_cast<double>(cand.weight) / static_cast<double>(maxWeight);
        float cost = 0.0F;
        if (ratio < 1.0 - 1e-6) {
            const double logRatio =
                std::log10(static_cast<double>(cand.weight)) - maxLog10;
            cost = static_cast<float>(static_cast<double>(scale) * logRatio);
            if (cost > 0.0F) {
                cost = 0.0F;
            }
        }
        candidates_.push_back(NormalizedKeyCandidate{cand.key, cost});
    }

    const char primaryLower = fcitx::charutils::tolower(primary_);
    std::ranges::sort(candidates_,
                      [primaryLower](const auto &lhs, const auto &rhs) {
                          if (lhs.cost != rhs.cost) {
                              return lhs.cost > rhs.cost;
                          }
                          const bool lhsPrimary = (lhs.key == primaryLower);
                          const bool rhsPrimary = (rhs.key == primaryLower);
                          if (lhsPrimary != rhsPrimary) {
                              return lhsPrimary;
                          }
                          return lhs.key < rhs.key;
                      });
}

NormalizedKeyInput
buildNormalizedKeyInput(char primary, const PinyinCorrectionProfile *profile,
                        float penaltyScale) {
    if (profile && !fcitx::charutils::isupper(primary) && primary != '\'' &&
        primary != '\0') {
        const auto &cands = profile->candidates(primary);
        if (!cands.empty()) {
            return NormalizedKeyInput(primary, cands, penaltyScale);
        }
    }
    return NormalizedKeyInput(primary, {}, penaltyScale);
}

std::vector<NormalizedKeyInput>
buildNormalizedKeyInputs(std::string_view text,
                         const PinyinCorrectionProfile *profile,
                         float penaltyScale) {
    std::vector<NormalizedKeyInput> result;
    result.reserve(text.size());
    for (char c : text) {
        result.push_back(buildNormalizedKeyInput(c, profile, penaltyScale));
    }
    return result;
}

SegmentGraph parseUserPinyinWeighted(std::string userPinyin,
                                     std::span<const NormalizedKeyInput> keys,
                                     PinyinFuzzyFlags flags,
                                     bool forceFullSegmentation) {
    assert(userPinyin.size() == keys.size());
    SegmentGraph result{std::move(userPinyin)};
    auto pinyin = result.data();
    const size_t n = pinyin.size();
    if (n == 0) {
        return result;
    }

    // When any key has tied zero-cost candidates (ambiguous primary), greedy
    // longest-match segmentation would miss valid alternative interpretations,
    // so build the full reachable segmentation graph instead.
    const bool useFullSegmentation =
        forceFullSegmentation ||
        std::ranges::any_of(keys, [](const NormalizedKeyInput &k) {
            return k.hasTiedPrimaryCandidates();
        });

    if (useFullSegmentation) {
        const auto &trie = getPinyinPrefixTrie();
        const bool allowCorrection = flags.test(PinyinFuzzyFlag::Correction);
        std::vector<uint8_t> reachable(n + 1, 0);
        reachable[0] = 1;

        for (size_t i = 0; i < n; ++i) {
            if (!reachable[i]) {
                continue;
            }
            if (pinyin[i] == '\'') {
                size_t j = i;
                while (j < n && pinyin[j] == '\'') {
                    ++j;
                }
                result.addNext(i, j);
                reachable[j] = 1;
                continue;
            }
            if (keys[i].isLiteralUpper()) {
                result.addNext(i, i + 1);
                reachable[i + 1] = 1;
                continue;
            }

            size_t maxLen = 0;
            while (maxLen < maxPinyinLength && i + maxLen < n) {
                const char ch = pinyin[i + maxLen];
                if (ch == '\'' || keys[i + maxLen].isLiteralUpper()) {
                    break;
                }
                ++maxLen;
            }

            std::array<bool, maxPinyinLength + 1> matchedLen{};
            if (maxLen > 0) {
                trie.traversePrefix(
                    keys.subspan(i, maxLen), allowCorrection,
                    [&](size_t depth, const PinyinPrefixTrie::Node &node, float,
                        bool isCorrection) {
                        if (nodeHasCompleteEntry(node, flags)) {
                            matchedLen[depth] = true;
                        } else if (!isCorrection &&
                                   node.bareInitial != PinyinInitial::Invalid) {
                            matchedLen[depth] = true;
                        }
                    });
            }

            bool matchedAny = false;
            for (size_t len = 1; len <= maxLen; ++len) {
                if (matchedLen[len]) {
                    result.addNext(i, i + len);
                    reachable[i + len] = 1;
                    matchedAny = true;
                }
            }
            if (!matchedAny ||
                (!matchedLen[1] && flags.test(PinyinFuzzyFlag::Letter) &&
                 std::ranges::any_of(
                     keys[i].candidates(), [](const auto &cand) {
                         return cand.cost == 0.0F &&
                                fcitx::charutils::islower(cand.key);
                     }))) {
                result.addNext(i, i + 1);
                reachable[i + 1] = 1;
            }
        }
        return result;
    }

    // Skip the correction pass and its degraded fallback when no key carries
    // weighted correction candidates.
    const bool hasAnyCorrectionCandidates =
        std::ranges::any_of(keys, [](const NormalizedKeyInput &k) {
            return k.hasCorrectionCandidates();
        });
    if (!hasAnyCorrectionCandidates) {
        flags = flags.unset(PinyinFuzzyFlag::Correction);
    }

    std::vector<PinyinFuzzyFlags> flagsToTry = {flags};
    if (flags.test(PinyinFuzzyFlag::Correction)) {
        flagsToTry.push_back(flags.unset(PinyinFuzzyFlag::Correction));
    }
    if (flags.test(PinyinFuzzyFlag::AdvancedTypo)) {
        flagsToTry.push_back(flags.unset(PinyinFuzzyFlag::AdvancedTypo)
                                 .unset(PinyinFuzzyFlag::Correction));
    }

    std::priority_queue<size_t, std::vector<size_t>, std::greater<>> q;
    q.push(0);
    while (!q.empty()) {
        size_t top;
        do {
            top = q.top();
            q.pop();
        } while (!q.empty() && q.top() == top);
        if (top >= n) {
            continue;
        }
        if (pinyin[top] == '\'') {
            size_t next = top;
            while (next < n && pinyin[next] == '\'') {
                ++next;
            }
            result.addNext(top, next);
            if (next < n) {
                q.push(next);
            }
            continue;
        }
        if (keys[top].isLiteralUpper()) {
            result.addNext(top, top + 1);
            q.push(top + 1);
            continue;
        }

        for (const auto fuzzyFlags : flagsToTry) {
            auto [valid, strLen, isCompletePinyin] =
                weightedLongestMatch(keys.subspan(top), fuzzyFlags);

            if (!valid || !isCompletePinyin) {
                result.addNext(top, top + strLen);
                q.push(top + strLen);
            } else {
                std::array<size_t, 2> nextSize;
                size_t nNextSize = 0;
                const char lastChar = keys[top + strLen - 1].topCandidateKey();

                if (strLen > 1 && top + strLen < n &&
                    pinyin[top + strLen] != '\'' &&
                    (lastChar == 'a' || lastChar == 'e' || lastChar == 'g' ||
                     lastChar == 'n' || lastChar == 'o' || lastChar == 'r' ||
                     lastChar == 'h' ||
                     fuzzyFlags.test(PinyinFuzzyFlag::Correction)) &&
                    hasWeightedMapMatch(keys.subspan(top, strLen - 1),
                                        fuzzyFlags)) {
                    auto nextMatch = weightedLongestMatch(
                        keys.subspan(top + strLen), fuzzyFlags);
                    auto nextMatchAlt = weightedLongestMatch(
                        keys.subspan(top + strLen - 1), fuzzyFlags);
                    auto matchSize = strLen + nextMatch.length;
                    auto matchSizeAlt = strLen - 1 + nextMatchAlt.length;

                    std::tuple<bool, bool, bool> compare(
                        nextMatch.valid, matchSize >= matchSizeAlt,
                        nextMatch.isCompletePinyin);
                    std::tuple<bool, bool, bool> compareAlt(
                        nextMatchAlt.valid, matchSizeAlt > strLen,
                        nextMatchAlt.isCompletePinyin);

                    if (compare >= compareAlt) {
                        result.addNext(top, top + strLen);
                        q.push(top + strLen);
                        nextSize[nNextSize++] = strLen;
                    }
                    if (compare <= compareAlt) {
                        result.addNext(top, top + strLen - 1);
                        q.push(top + strLen - 1);
                        nextSize[nNextSize++] = strLen - 1;
                    }
                } else {
                    result.addNext(top, top + strLen);
                    q.push(top + strLen);
                    nextSize[nNextSize++] = strLen;
                }

                for (size_t i = 0; i < nNextSize; i++) {
                    assert(nextSize[i] <= maxPinyinLength);
                    char normBuf[maxPinyinLength];
                    for (size_t k = 0; k < nextSize[i]; ++k) {
                        normBuf[k] = keys[top + k].topCandidateKey();
                    }
                    const std::string_view nextPinyin(normBuf, nextSize[i]);
                    if (nextPinyin == "din" || nextPinyin == "bon" ||
                        nextPinyin == "won") {
                        result.addNext(top, top + 2);
                        result.addNext(top + 2, top + 3);
                    } else if (nextPinyin == "bong" || nextPinyin == "wong") {
                        result.addNext(top, top + 2);
                        result.addNext(top + 2, top + 4);
                        result.addNext(top + 2, top + 3);
                        q.push(top + 3);
                    } else if ((nextPinyin.size() >= 4 &&
                                fuzzyFlags.test(PinyinFuzzyFlag::Inner)) ||
                               (nextPinyin.size() == 3 &&
                                flags.test(PinyinFuzzyFlag::InnerShort))) {
                        const auto &innerSegments = getInnerSegmentV2();
                        auto iter = innerSegments.find(nextPinyin);
                        if (iter != innerSegments.end()) {
                            for (const auto &innerSeg : iter->second) {
                                result.addNext(top,
                                               top + innerSeg.first.size());
                                result.addNext(top + innerSeg.first.size(),
                                               top + nextSize[i]);
                            }
                        }
                    } else if (nextPinyin.size() == 2 &&
                               flags.test(PinyinFuzzyFlag::InnerShort) &&
                               nextPinyin == "ng") {
                        result.addNext(top, top + 1);
                        result.addNext(top + 1, top + 2);
                    }
                }
            }
        }
    }
    return result;
}

MatchedWeightedPinyinSyllables
stringToWeightedSyllables(std::span<const NormalizedKeyInput> keys,
                          PinyinFuzzyFlags flags) {
    MatchedWeightedPinyinSyllables result;
    if (keys.empty()) {
        return result;
    }

    struct RawMatch {
        PinyinSyllable syl;
        PinyinFuzzyFlags baseFlags;
        float correctionCost;
        bool isCorrection;
    };
    boost::container::small_vector<RawMatch, 16> rawMatches;

    const auto &trie = getPinyinPrefixTrie();
    trie.traverseExactLength(
        keys, flags.test(PinyinFuzzyFlag::Correction),
        [&](const PinyinPrefixTrie::Node &node, float accCost,
            bool isCorrection) {
            for (const auto &item : node.entries) {
                if (flags.test(item.flags())) {
                    auto combined = item.flags();
                    if (isCorrection) {
                        combined |= PinyinFuzzyFlag::Correction;
                    }
                    rawMatches.push_back(
                        RawMatch{.syl = {item.initial(), item.final()},
                                 .baseFlags = combined,
                                 .correctionCost = accCost,
                                 .isCorrection = isCorrection});
                }
            }
            if (!isCorrection && node.bareInitial != PinyinInitial::Invalid) {
                rawMatches.push_back(
                    RawMatch{.syl = {node.bareInitial, PinyinFinal::Invalid},
                             .baseFlags = PinyinFuzzyFlag::None,
                             .correctionCost = 0.0F,
                             .isCorrection = false});
            }
        });

    if (keys.size() == 1) {
        if (keys[0].isLiteralUpper()) {
            rawMatches.push_back(RawMatch{
                .syl = {PinyinInitial::Zero, PinyinEncoder::letterToFinal(
                                                 keys[0].candidates()[0].key)},
                .baseFlags = PinyinFuzzyFlag::None,
                .correctionCost = 0.0F,
                .isCorrection = false});
        } else if (flags.test(PinyinFuzzyFlag::Letter)) {
            for (const auto &cand : keys[0].candidates()) {
                if (cand.cost < 0.0F) {
                    break;
                }
                if (fcitx::charutils::islower(cand.key)) {
                    rawMatches.push_back(RawMatch{
                        .syl = {PinyinInitial::Zero,
                                PinyinEncoder::letterToFinal(cand.key)},
                        .baseFlags = PinyinFuzzyFlag::Letter,
                        .correctionCost = 0.0F,
                        .isCorrection = false});
                }
            }
        }
    }

    // Non-correction matches first (preserving PinyinMap order), then
    // correction matches ordered by descending weight.
    std::ranges::stable_sort(rawMatches,
                             [](const RawMatch &lhs, const RawMatch &rhs) {
                                 if (lhs.isCorrection != rhs.isCorrection) {
                                     return !lhs.isCorrection;
                                 }
                                 return lhs.correctionCost > rhs.correctionCost;
                             });

    for (const auto &match : rawMatches) {
        mergeWeightedFuzzy(result, match.syl, flags, /*isSp=*/false,
                           match.baseFlags, match.correctionCost,
                           match.isCorrection);
    }

    if (result.empty()) {
        result.emplace_back(
            std::piecewise_construct,
            std::forward_as_tuple(PinyinInitial::Invalid),
            std::forward_as_tuple(1, std::make_pair(PinyinFinal::Invalid,
                                                    WeightedPinyinFuzzy{})));
    }
    return result;
}

SegmentGraph
parseUserShuangpinWeighted(std::string userPinyin,
                           std::span<const NormalizedKeyInput> keys,
                           const ShuangpinProfile &sp, PinyinFuzzyFlags flags) {
    assert(userPinyin.size() == keys.size());
    flags = flags.unset(PinyinFuzzyFlag::AdvancedTypo);
    SegmentGraph result{std::move(userPinyin)};
    auto pinyin = result.data();

    size_t i = 0;
    while (i < pinyin.size()) {
        auto start = i;
        while (i < pinyin.size() && pinyin[i] == '\'') {
            i++;
        }
        if (start != i) {
            result.addNext(start, i);
            continue;
        }
        if (keys[i].isLiteralUpper()) {
            result.addNext(i, i + 1);
            i += 1;
            continue;
        }
        size_t maxLen = 1;
        if (i + 1 < pinyin.size() && pinyin[i + 1] != '\'' &&
            !keys[i + 1].isLiteralUpper()) {
            maxLen = 2;
        }

        if (maxLen == 2 && shuangpinHasMatch(keys.subspan(i, 2), sp, flags)) {
            result.addNext(i, i + 2);
            i += 2;
        } else {
            result.addNext(i, i + 1);
            i += 1;
        }
    }

    if (pinyin.size() >= 4 && flags.test(PinyinFuzzyFlag::PartialSp)) {
        size_t idx = 0;
        while (idx < pinyin.size()) {
            size_t start = idx;
            while (idx < pinyin.size() && pinyin[idx] == '\'') {
                idx++;
            }
            if (start != idx) {
                continue;
            }
            if (!result.ensureNode(idx).isChild(&result.ensureNode(idx + 1))) {
                result.addNext(idx, idx + 1);
            }
            idx += 1;
        }
    }

    return result;
}

MatchedWeightedPinyinSyllables
shuangpinToWeightedSyllables(std::span<const NormalizedKeyInput> keys,
                             const ShuangpinProfile &sp,
                             PinyinFuzzyFlags flags) {
    assert(keys.size() <= 2);
    MatchedWeightedPinyinSyllables result;
    if (keys.empty()) {
        return result;
    }

    if (keys.size() > 1) {
        flags = flags.unset(PinyinFuzzyFlag::PartialFinal);
    }

    const auto &table = sp.table();
    const bool allowCorrection = flags.test(PinyinFuzzyFlag::Correction);

    struct RawMatch {
        PinyinSyllable syl;
        PinyinFuzzyFlags baseFlags;
        float correctionCost;
        bool isCorrection;
    };
    boost::container::small_vector<RawMatch, 16> rawMatches;

    if (keys.size() == 1) {
        for (const auto &c0 : keys[0].candidates()) {
            if (c0.cost < 0.0F) {
                continue;
            }
            std::string k(1, c0.key);
            if (auto iter = table.find(k); iter != table.end()) {
                for (const auto &p : iter->second) {
                    if (!p.second.test(PinyinFuzzyFlag::Correction) &&
                        flags.test(p.second)) {
                        rawMatches.push_back(RawMatch{.syl = p.first,
                                                      .baseFlags = p.second,
                                                      .correctionCost = 0.0F,
                                                      .isCorrection = false});
                    }
                }
            }
        }
        if (keys[0].isLiteralUpper()) {
            rawMatches.push_back(RawMatch{
                .syl = {PinyinInitial::Zero, PinyinEncoder::letterToFinal(
                                                 keys[0].candidates()[0].key)},
                .baseFlags = PinyinFuzzyFlag::None,
                .correctionCost = 0.0F,
                .isCorrection = false});
        } else if (flags.test(PinyinFuzzyFlag::Letter)) {
            for (const auto &cand : keys[0].candidates()) {
                if (cand.cost < 0.0F) {
                    break;
                }
                if (fcitx::charutils::islower(cand.key)) {
                    rawMatches.push_back(RawMatch{
                        .syl = {PinyinInitial::Zero,
                                PinyinEncoder::letterToFinal(cand.key)},
                        .baseFlags = PinyinFuzzyFlag::Letter,
                        .correctionCost = 0.0F,
                        .isCorrection = false});
                }
            }
        }
    } else {
        for (const auto &c0 : keys[0].candidates()) {
            const bool corr0 = c0.cost < 0.0F;
            if (corr0 && !allowCorrection) {
                continue;
            }
            for (const auto &c1 : keys[1].candidates()) {
                const bool corr1 = c1.cost < 0.0F;
                if (corr1 && !allowCorrection) {
                    continue;
                }
                const size_t corrCount = (corr0 ? 1 : 0) + (corr1 ? 1 : 0);
                const float accCost = c0.cost + c1.cost;
                if (corrCount >= 2 &&
                    accCost < kSyllableMultiCorrectionCostLimit) {
                    continue;
                }
                std::string k;
                k.push_back(c0.key);
                k.push_back(c1.key);
                auto iter = table.find(k);
                if (iter == table.end()) {
                    continue;
                }
                for (const auto &p : iter->second) {
                    if (p.second.test(PinyinFuzzyFlag::Correction)) {
                        continue;
                    }
                    if (flags.test(p.second)) {
                        auto combined = p.second;
                        if (corrCount > 0) {
                            combined |= PinyinFuzzyFlag::Correction;
                        }
                        rawMatches.push_back(
                            RawMatch{.syl = p.first,
                                     .baseFlags = combined,
                                     .correctionCost = accCost,
                                     .isCorrection = corrCount > 0});
                    }
                }
            }
        }
    }

    std::ranges::stable_sort(rawMatches,
                             [](const RawMatch &lhs, const RawMatch &rhs) {
                                 if (lhs.isCorrection != rhs.isCorrection) {
                                     return !lhs.isCorrection;
                                 }
                                 return lhs.correctionCost > rhs.correctionCost;
                             });

    for (const auto &match : rawMatches) {
        mergeWeightedFuzzy(result, match.syl, flags, /*isSp=*/true,
                           match.baseFlags, match.correctionCost,
                           match.isCorrection);
    }

    if (result.empty()) {
        result.emplace_back(
            std::piecewise_construct,
            std::forward_as_tuple(PinyinInitial::Invalid),
            std::forward_as_tuple(1, std::make_pair(PinyinFinal::Invalid,
                                                    WeightedPinyinFuzzy{})));
    }
    return result;
}

} // namespace libime
