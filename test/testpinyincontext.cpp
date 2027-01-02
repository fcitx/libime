/*
 * SPDX-FileCopyrightText: 2017-2017 CSSlayer <wengxt@gmail.com>
 *
 * SPDX-License-Identifier: LGPL-2.1-or-later
 */

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <memory>
#include <ostream>
#include <span>
#include <sstream>
#include <string>
#include <string_view>
#include <unordered_set>
#include <vector>
#include <fcitx-utils/log.h>
#include "libime/core/historybigram.h"
#include "libime/core/lattice.h"
#include "libime/core/userlanguagemodel.h"
#include "libime/pinyin/constants.h"
#include "libime/pinyin/pinyincontext.h"
#include "libime/pinyin/pinyincorrectionprofile.h"
#include "libime/pinyin/pinyindecoder.h"
#include "libime/pinyin/pinyindictionary.h"
#include "libime/pinyin/pinyinencoder.h"
#include "libime/pinyin/pinyinime.h"
#include "libime/pinyin/pinyinpreedit.h"
#include "libime/pinyin/shuangpinprofile.h"
#include "testdir.h"

using namespace libime;

namespace {

void checkCandidateSet(const PinyinContext &context) {
    std::unordered_set<std::string> candidates;
    for (const auto &candidate : context.candidates()) {
        candidates.insert(candidate.toString());
    }

    FCITX_ASSERT(candidates == context.candidateSet());
}

void checkCandidatesToCursorSet(const PinyinContext &context) {
    std::unordered_set<std::string> candidates;
    for (const auto &candidate : context.candidatesToCursor()) {
        candidates.insert(candidate.toString());
    }

    FCITX_ASSERT(candidates == context.candidatesToCursorSet());
}

} // namespace

int main() {
    PinyinIME ime(
        std::make_unique<PinyinDictionary>(),
        std::make_unique<UserLanguageModel>(LIBIME_BINARY_DIR "/data/sc.lm"));
    ime.model()->history().add({"字迹", "格子"});
    // add a manual dict
    std::stringstream ss;
    ss << "献世 xian'shi 0.0\n";
    ime.dict()->load(PinyinDictionary::SystemDict,
                     LIBIME_BINARY_DIR "/data/sc.dict",
                     PinyinDictFormat::Binary);
    ime.dict()->load(PinyinDictionary::UserDict, ss, PinyinDictFormat::Text);
    ime.dict()->addWord(1, "zi'ji'ge'zi", "自机各自");
    ime.setFuzzyFlags(PinyinFuzzyFlag::Inner);
    PinyinContext c(&ime);

    {
        c.type("xian");
        std::unordered_set<size_t> xiEndIndexes;
        for (const auto &candidate : c.candidates()) {
            if (candidate.toString() == "洗") {
                xiEndIndexes.insert(candidate.sentence().back()->to()->index());
            }
        }
        FCITX_ASSERT(xiEndIndexes.size() == 2) << xiEndIndexes.size();
        FCITX_ASSERT(c.candidateSet().count("洗") == 1);
        c.clear();
    }

    c.type("xianshi");

    std::cout << c.sentence() << std::endl;
    std::cout << c.preedit() << std::endl;
    for (const auto &candidate : c.candidates()) {
        std::cout << candidate.toString() << std::endl;
    }
    std::cout << "--------------------------------" << std::endl;
    c.select(40);
    std::cout << c.sentence() << std::endl;
    std::cout << c.preedit() << std::endl;
    for (const auto &candidate : c.candidates()) {
        std::cout << candidate.toString() << std::endl;
    }
    std::cout << "--------------------------------" << std::endl;
    c.cancel();
    std::cout << c.sentence() << std::endl;
    std::cout << c.preedit() << std::endl;
    for (const auto &candidate : c.candidates()) {
        std::cout << candidate.toString() << std::endl;
    }
    std::cout << "--------------------------------" << std::endl;
    c.type("shi'");
    std::cout << c.sentence() << std::endl;
    std::cout << c.preedit() << std::endl;
    for (const auto &candidate : c.candidates()) {
        std::cout << candidate.toString() << std::endl;
    }
    std::cout << "--------------------------------" << std::endl;
    int i = 0;
    for (const auto &candidate : c.candidates()) {
        if (candidate.toString() == "西安市") {
            break;
        }
        i++;
    }
    c.select(i);
    FCITX_ASSERT(!c.selected());
    std::cout << c.sentence() << std::endl;
    std::cout << c.preedit() << std::endl;
    for (const auto &candidate : c.candidates()) {
        std::cout << candidate.toString() << std::endl;
    }
    std::cout << "--------------------------------" << std::endl;
    c.select(0);
    FCITX_ASSERT(c.selected()) << c.sentence() << " " << c.preedit();
    std::cout << c.sentence() << std::endl;
    std::cout << c.preedit() << std::endl;
    for (const auto &candidate : c.candidates()) {
        std::cout << candidate.toString() << std::endl;
    }
    std::cout << "--------------------------------" << std::endl;
    c.clear();
    FCITX_ASSERT(!c.selected());
    std::cout << c.sentence() << std::endl;
    std::cout << c.preedit() << std::endl;
    for (const auto &candidate : c.candidates()) {
        std::cout << candidate.toString() << std::endl;
    }
    std::cout << "--------------------------------" << std::endl;
    c.type("zi'ji'ge'zi'");
    FCITX_ASSERT(!c.selected());
    std::cout << c.sentence() << std::endl;
    std::cout << c.preedit() << std::endl;
    for (const auto &candidate : c.candidates()) {
        std::cout << candidate.toString() << std::endl;
    }
    std::cout << "--------------------------------" << std::endl;
    i = 0;
    for (const auto &candidate : c.candidates()) {
        if (candidate.toString() == "子集") {
            break;
        }
        i++;
    }
    c.select(i);
    FCITX_ASSERT(!c.selected());
    std::cout << c.sentence() << std::endl;
    std::cout << c.preedit() << std::endl;
    for (const auto &candidate : c.candidates()) {
        std::cout << candidate.toString() << std::endl;
    }

    std::cout << "--------------------------------" << std::endl;
    c.select(0);
    FCITX_ASSERT(c.selected()) << c.sentence() << " " << c.preedit();
    std::cout << c.sentence() << std::endl;
    std::cout << c.preedit() << std::endl;
    c.clear();
    c.type("n");
    for (const auto &candidate : c.candidates()) {
        for (const auto *node : candidate.sentence()) {
            const auto &pinyin = node->as<PinyinLatticeNode>().encodedPinyin();
            std::cout << node->word();
            if (!pinyin.empty()) {
                std::cout << " " << PinyinEncoder::decodeFullPinyin(pinyin);
            }
        }
        std::cout << std::endl;
    }

    std::cout << "--------------------------------" << std::endl;
    {
        c.clear();
        c.type("nvedai");
        std::array<size_t, 7> expectedCursor = {0, 1, 3, 4, 6, 7, 8};
        for (size_t i = 0; i <= c.size(); i++) {
            c.setCursor(i);
            size_t actualCursor =
                c.preeditWithCursor(PinyinPreeditMode::Pinyin).second;
            FCITX_ASSERT(actualCursor == expectedCursor[i])
                << "Raw Cursor: " << i << " Cursor: " << actualCursor
                << " Expected: " << expectedCursor[i];
        }
        FCITX_ASSERT(c.preedit(PinyinPreeditMode::Pinyin) == "nüe dai");
    }

    {
        c.clear();
        c.type("xi'an");
        std::array<size_t, 6> expectedCursor = {0, 1, 2, 4, 6, 7};
        for (size_t i = 0; i <= c.size(); i++) {
            c.setCursor(i);
            size_t actualCursor =
                c.preeditWithCursor(PinyinPreeditMode::RawText).second;
            FCITX_ASSERT(actualCursor == expectedCursor[i])
                << "Raw Cursor: " << i << " Cursor: " << actualCursor
                << " Expected: " << expectedCursor[i];
        }
        FCITX_ASSERT(c.preedit(PinyinPreeditMode::RawText) == "xi ' an");
    }

    {
        c.clear();
        c.type("nianglanghang");
        checkCandidatesToCursorSet(c);
        size_t i = 0;
        for (const auto &candidate : c.candidatesToCursor()) {
            if (candidate.toString() == "娘") {
                break;
            }
            i++;
        }
        FCITX_ASSERT(i < c.candidatesToCursor().size());
        c.selectCandidatesToCursor(i);
        i = c.size();
        while (i > 0) {
            --i;
            c.setCursor(i);
            checkCandidatesToCursorSet(c);
        }
    }

    {
        c.clear();
        c.type("hellonihao");
        c.selectCustom(5, "Hello");
        size_t i = 0;
        for (const auto &candidate : c.candidatesToCursor()) {
            if (candidate.toString() == "你") {
                break;
            }
            i++;
        }
        FCITX_ASSERT(i < c.candidatesToCursor().size());
        c.selectCandidatesToCursor(i);

        FCITX_ASSERT(!c.selected());
        c.selectCustom(3, "What");

        FCITX_ASSERT(c.selected());
        FCITX_ASSERT(c.selectedSentence() == "Hello你What");
    }

    {
        c.clear();
        c.type("shounihao");
        auto shouPinyin = PinyinEncoder::encodeFullPinyin("shou");
        c.selectCustom(4, "✋",
                       std::string_view(shouPinyin.data(), shouPinyin.size()));
        size_t i = 0;
        for (const auto &candidate : c.candidatesToCursor()) {
            if (candidate.toString() == "你好") {
                break;
            }
            i++;
        }
        FCITX_ASSERT(i < c.candidatesToCursor().size());
        c.selectCandidatesToCursor(i);

        FCITX_ASSERT(c.selected());
        c.learn();

        c.clear();
        c.type("shounihao");
        FCITX_ASSERT(c.candidatesToCursorSet().count("✋你好") > 0);
    }
    {
        c.clear();
        c.type("er");
        c.selectCustom(2, "");
        FCITX_ASSERT(c.selected());
        FCITX_ASSERT(c.selectedSentence() == "");
        FCITX_ASSERT(c.selectedWords().size() == 1);
        FCITX_ASSERT(c.selectedWords().front().empty());
        FCITX_ASSERT(c.selectedWordsWithPinyin().size() == 1);
    }

    // Check that context words can change prediction.
    {
        {
            c.clear();
            c.type("ta");
            size_t i = 0;
            for (const auto &candidate : c.candidatesToCursor()) {
                if (candidate.toString() == "她") {
                    break;
                }
                i++;
            }
            FCITX_ASSERT(i > 0) << i;
        }
        {
            c.clear();
            c.setContextWords({"我", "不", "知道"});
            FCITX_ASSERT(c.contextWords() ==
                         std::vector<std::string>{"不", "知道"});
            c.setContextWords({"谁", "他"});
            FCITX_ASSERT(c.contextWords() ==
                         std::vector<std::string>{"谁", "他"});
            c.appendContextWords({"爱"});
            FCITX_ASSERT(c.contextWords() ==
                         std::vector<std::string>{"他", "爱"});
            c.type("ta");
            size_t i = 0;
            for (const auto &candidate : c.candidatesToCursor()) {
                if (candidate.toString() == "她") {
                    break;
                }
                i++;
            }
            FCITX_ASSERT(i == 0) << i;
        }
    }

    // Regression test: context words changes must immediately refresh
    // candidates and invalidate cached lattice states without leaving dangling
    // WordNode pointers in cached State objects.
    {
        c.clear();
        c.clearContextWords();
        c.type("ta");
        FCITX_ASSERT(!c.candidatesToCursor().empty());
        FCITX_ASSERT(c.candidatesToCursor().front().toString() != "她");
        c.setContextWords({"他", "爱"});
        FCITX_ASSERT(!c.candidatesToCursor().empty());
        FCITX_ASSERT(c.candidatesToCursor().front().toString() == "她");
        c.clearContextWords();
        FCITX_ASSERT(!c.candidatesToCursor().empty());
        FCITX_ASSERT(c.candidatesToCursor().front().toString() != "她");
        c.setContextWords({"他", "爱"});
        FCITX_ASSERT(c.candidatesToCursor().front().toString() == "她");
        c.setContextWords({});
        FCITX_ASSERT(c.candidatesToCursor().front().toString() != "她");

        // Partial selection with a shared syllable prefix must not reuse stale
        // cached start states for the remaining segments.
        c.clear();
        c.clearContextWords();
        c.type("zijiziji");
        size_t zijiIdx = 0;
        for (const auto &candidate : c.candidates()) {
            if (candidate.toString() == "字迹") {
                break;
            }
            ++zijiIdx;
        }
        FCITX_ASSERT(zijiIdx < c.candidates().size());
        c.select(zijiIdx);
        FCITX_ASSERT(!c.selected());

        PinyinContext refContext(&ime);
        refContext.setContextWordsWithPinyin(c.selectedWordsWithPinyin());
        refContext.type("ziji");
        FCITX_ASSERT(c.candidates().size() == refContext.candidates().size());
        for (size_t idx = 0; idx < c.candidates().size(); ++idx) {
            FCITX_ASSERT(c.candidates()[idx].toString() ==
                         refContext.candidates()[idx].toString());
            FCITX_ASSERT(std::abs(c.candidates()[idx].score() -
                                  refContext.candidates()[idx].score()) <
                         1e-4F);
        }

        auto encodePy = [](std::string_view py) {
            auto encoded = PinyinEncoder::encodeFullPinyin(py);
            return std::string(encoded.data(), encoded.size());
        };
        const auto dianNaoPy = encodePy("dian'nao");
        const auto jianPanPy = encodePy("jian'pan");
        const auto ceShiPy = encodePy("ce'shi");
        const auto yuYanPy = encodePy("yu'yan");

        const std::vector<std::string> pool = {"中国", "北京", "上海", "电脑",
                                               "键盘", "测试", "语言", "开发"};
        uint32_t rng = 12345U;
        auto nextRng = [&rng]() {
            rng = rng * 1664525U + 1013904223U;
            return rng >> 16U;
        };
        for (int round = 0; round < 8; ++round) {
            c.clear();
            c.clearContextWords();
            c.type("ziran");
            for (int step = 0; step < 120; ++step) {
                const auto action = nextRng() % 8U;
                if (action == 0) {
                    c.setContextWords({pool[nextRng() % pool.size()],
                                       pool[nextRng() % pool.size()]});
                } else if (action == 1) {
                    c.appendContextWords({pool[nextRng() % pool.size()]});
                } else if (action == 2) {
                    c.clearContextWords();
                } else if (action == 3) {
                    c.setContextWordsWithPinyin(
                        {{"电脑", dianNaoPy}, {"键盘", jianPanPy}});
                } else if (action == 4) {
                    c.appendContextWordsWithPinyin(
                        {{"测试", ceShiPy}, {"语言", yuYanPy}});
                } else if (action == 5) {
                    c.type(std::string(
                        1, static_cast<char>('a' + (nextRng() % 26))));
                } else if (action == 6) {
                    const auto n = c.candidatesToCursor().size();
                    if (n > 0) {
                        c.selectCandidatesToCursor(nextRng() % n);
                    }
                } else {
                    c.backspace();
                }
                checkCandidateSet(c);
                checkCandidatesToCursorSet(c);
            }
        }
        c.clear();
        c.clearContextWords();
    }

    {
        c.clear();
        c.clearContextWords();
        auto wordCandidateLimit = ime.wordCandidateLimit();
        ime.setWordCandidateLimit(1);
        c.type("ziran");
        checkCandidateSet(c);
        ime.setWordCandidateLimit(wordCandidateLimit);
    }

    {
        c.clear();
        c.clearContextWords();
        c.type("ziran");
        checkCandidateSet(c);
        c.clear();
        FCITX_ASSERT(!ime.model()->history().containsBigram("他", "爱"));
        c.type("taai");
        checkCandidateSet(c);
        checkCandidatesToCursorSet(c);
        size_t i = 0;
        for (const auto &candidate : c.candidatesToCursor()) {
            if (candidate.toString() == "他爱") {
                break;
            }
            i++;
        }
        FCITX_ASSERT(i < c.candidatesToCursor().size());
        c.selectCandidatesToCursor(i);

        FCITX_ASSERT(c.selected());
        FCITX_ASSERT(c.selectedSentence() == "他爱");
        c.learn();
        c.clear();
        FCITX_ASSERT(ime.model()->history().containsBigram("他", "爱"));
    }

    {
        c.clear();
        c.clearContextWords();
        auto checkPartialScores = [&ime](const PinyinContext &context) {
            const auto penalty =
                ime.model()->unknownPenalty() / PINYIN_DISTANCE_PENALTY_FACTOR;
            size_t checkedPartial = 0;
            for (const auto &candidate : context.candidates()) {
                if (candidate.sentence().empty()) {
                    continue;
                }
                const auto *endpoint = candidate.sentence().back()->to();
                if (endpoint->index() == context.size()) {
                    continue;
                }
                size_t distance = 0;
                while (!endpoint->nexts().empty()) {
                    endpoint = &endpoint->nexts().front();
                    ++distance;
                }
                const auto expected = candidate.sentence().back()->score() +
                                      static_cast<float>(distance) * penalty;
                FCITX_ASSERT(std::abs(candidate.score() - expected) < 0.0001F);
                ++checkedPartial;
            }
            FCITX_ASSERT(checkedPartial > 0);
        };

        c.type("xianshi");
        checkPartialScores(c);
        c.type("hao");
        checkPartialScores(c);
        for (int i = 0; i < 6; ++i) {
            c.backspace();
        }
        checkPartialScores(c);
    }

    {
        c.clear();
        c.clearContextWords();
        c.type("xianshihao");
        // Move cursor to the end of "xianshi" (index 7), truncating multi-word
        // candidates that span past the cursor.
        c.setCursor(7);
        checkCandidatesToCursorSet(c);
        for (const auto &candidate : c.candidatesToCursor()) {
            FCITX_ASSERT(!candidate.sentence().empty());
            FCITX_ASSERT(candidate.sentence().back()->to()->index() <= 7);
        }
        bool checkedTruncatedPrefix = false;
        for (const auto &candidate : c.candidates()) {
            const auto &sentence = candidate.sentence();
            if (sentence.size() <= 1 || sentence.back()->to()->index() <= 7) {
                continue;
            }
            auto prefix = sentence;
            while (!prefix.empty() && prefix.back()->to()->index() > 7) {
                prefix.pop_back();
            }
            if (!prefix.empty()) {
                std::string text;
                for (const auto *node : prefix) {
                    text += node->word();
                }
                FCITX_ASSERT(c.candidatesToCursorSet().count(text) > 0) << text;
                checkedTruncatedPrefix = true;
            }
        }
        FCITX_ASSERT(checkedTruncatedPrefix);
    }

    // Pinned pinyin support, unified action stack (select + pin +
    // cancel/erase/setCursor), and pin behavior for Full Pinyin and Shuangpin.
    {
        c.clear();
        c.clearContextWords();
        auto savedFlags = ime.fuzzyFlags();

        // Sequential prefix pinning in Full Pinyin ("wofangan" -> pin "wo",
        // then "fan").
        ime.setFuzzyFlags(PinyinFuzzyFlag::None);
        c.setUseShuangpin(false);
        c.type("wofangan");
        const PinyinSyllable sylWo(PinyinInitial::W, PinyinFinal::O);
        const PinyinSyllable sylFan(PinyinInitial::F, PinyinFinal::AN);
        const PinyinSyllable sylFang(PinyinInitial::F, PinyinFinal::ANG);
        const PinyinSyllable sylGan(PinyinInitial::G, PinyinFinal::AN);

        const PinyinSyllable sylW(PinyinInitial::W, PinyinFinal::Invalid);
        const PinyinSyllable sylFa(PinyinInitial::F, PinyinFinal::A);
        const PinyinSyllable sylF(PinyinInitial::F, PinyinFinal::Invalid);
        auto candPy0 = c.candidatePinyins();
        FCITX_ASSERT(candPy0 == (std::vector<std::pair<size_t, PinyinSyllable>>{
                                    {2, sylWo}, {1, sylW}}));

        FCITX_ASSERT(c.pinPinyin(2, sylWo));
        FCITX_ASSERT(c.canCancel());
        FCITX_ASSERT(c.selectedLength() == 0);

        // After pinning "wo", candidatePinyins() returns scored "fang" and
        // "fan" first, followed by pruned prefixes "fa" and "f".
        auto candPy2 = c.candidatePinyins();
        FCITX_ASSERT(candPy2.size() == 4) << candPy2.size();
        FCITX_ASSERT(std::ranges::find(candPy2.begin(), candPy2.begin() + 2,
                                       std::pair<size_t, PinyinSyllable>{
                                           4, sylFang}) != candPy2.begin() + 2);
        FCITX_ASSERT(std::ranges::find(candPy2.begin(), candPy2.begin() + 2,
                                       std::pair<size_t, PinyinSyllable>{
                                           3, sylFan}) != candPy2.begin() + 2);
        FCITX_ASSERT(candPy2[2] == std::pair<size_t, PinyinSyllable>{2, sylFa});
        FCITX_ASSERT(candPy2[3] == std::pair<size_t, PinyinSyllable>{1, sylF});

        FCITX_ASSERT(c.pinPinyin(3, sylFan));
        FCITX_ASSERT(c.candidateSet().contains("我反感"))
            << c.sentence() << " " << c.preedit(PinyinPreeditMode::Pinyin);
        FCITX_ASSERT(!c.candidateSet().contains("我方案"));
        FCITX_ASSERT(c.preedit(PinyinPreeditMode::Pinyin) == "wo fan gan")
            << c.preedit(PinyinPreeditMode::Pinyin);

        // Pinning validation negative cases.
        FCITX_ASSERT(!c.pinPinyin(0, sylGan));
        FCITX_ASSERT(!c.pinPinyin(99, sylGan));
        FCITX_ASSERT(!c.pinPinyin(
            1, PinyinSyllable(PinyinInitial::Invalid, PinyinFinal::A)));
        FCITX_ASSERT(!c.pinPinyin(
            1, PinyinSyllable(PinyinInitial::Zero, PinyinFinal::Invalid)));
        FCITX_ASSERT(
            !c.pinPinyin(1, PinyinSyllable(PinyinInitial::B, PinyinFinal::V)));

        // Interleaved stack: Pin(wo) -> Pin(fan) -> Select("我") -> Pin(gan).
        // Selecting "我" keeps subsequent Pin(fan) active!
        size_t woIdx = 0;
        for (; woIdx < c.candidates().size(); ++woIdx) {
            if (c.candidates()[woIdx].toString() == "我") {
                break;
            }
        }
        FCITX_ASSERT(woIdx < c.candidates().size());
        c.select(woIdx);
        FCITX_ASSERT(c.selectedLength() == 2);
        FCITX_ASSERT(c.pinnedEnd() == 5);
        FCITX_ASSERT(c.selectedSentence() == "我");
        FCITX_ASSERT(c.candidateSet().contains("反感"));
        FCITX_ASSERT(!c.candidateSet().contains("方案"));

        FCITX_ASSERT(c.pinPinyin(3, sylGan));
        FCITX_ASSERT(c.pinnedEnd() == 8);
        // Nothing left after pinning all 8 bytes.
        FCITX_ASSERT(c.candidatePinyins().empty());
        FCITX_ASSERT(!c.pinPinyin(1, sylGan));

        // LIFO cancel: unpin gan -> unselect "我" (restores wo!) -> unpin fan
        // -> unpin wo.
        c.cancel();
        FCITX_ASSERT(c.selectedLength() == 2);
        FCITX_ASSERT(c.pinnedEnd() == 5);
        FCITX_ASSERT(c.candidateSet().contains("反感"));
        FCITX_ASSERT(!c.candidateSet().contains("方案"));

        c.cancel();
        FCITX_ASSERT(c.selectedLength() == 0);
        FCITX_ASSERT(c.pinnedEnd() == 5);
        FCITX_ASSERT(c.candidateSet().contains("我反感"));
        FCITX_ASSERT(!c.candidateSet().contains("我方案"));

        c.cancel();
        FCITX_ASSERT(c.canCancel());
        FCITX_ASSERT(c.pinnedEnd() == 2);

        c.cancel();
        FCITX_ASSERT(!c.canCancel());
        FCITX_ASSERT(c.pinnedEnd() == 0);

        // Cursor invariant: pinnedEnd <= cursor.
        // Moving cursor left cancels pins (and selections) past cursor;
        // pinning past cursor advances cursor to pinnedEnd.
        c.clear();
        c.type("wofangan");
        c.setCursor(1);
        FCITX_ASSERT(c.pinPinyin(2, sylWo));
        FCITX_ASSERT(c.cursor() == 2);
        c.setCursor(8);
        FCITX_ASSERT(c.pinPinyin(3, sylFan));
        woIdx = 0;
        for (; woIdx < c.candidates().size(); ++woIdx) {
            if (c.candidates()[woIdx].toString() == "我") {
                break;
            }
        }
        FCITX_ASSERT(woIdx < c.candidates().size());
        c.select(woIdx);
        FCITX_ASSERT(c.selectedLength() == 2);
        FCITX_ASSERT(!c.candidateSet().contains("方案"));

        // setCursor(3) cancels Pin(2..5, fan) while keeping Select(0..2, "我").
        c.setCursor(3);
        FCITX_ASSERT(c.selectedLength() == 2);
        FCITX_ASSERT(c.pinnedEnd() == 2);
        FCITX_ASSERT(c.candidateSet().contains("方案"));

        // Re-pin fan on "wofan", then backspace at end invalidates Pin(2..5)
        // while keeping Select(0..2, "我").
        c.clear();
        c.type("wofan");
        FCITX_ASSERT(c.pinPinyin(2, sylWo));
        FCITX_ASSERT(c.pinPinyin(3, sylFan));
        woIdx = 0;
        for (; woIdx < c.candidates().size(); ++woIdx) {
            if (c.candidates()[woIdx].toString() == "我") {
                break;
            }
        }
        FCITX_ASSERT(woIdx < c.candidates().size());
        c.select(woIdx);
        c.backspace();
        FCITX_ASSERT(c.userInput() == "wofa");
        FCITX_ASSERT(c.selectedLength() == 2);

        // setCursor(1) cancels Select(0..2, "我") and Pin(0..2, wo) as well.
        c.setCursor(1);
        FCITX_ASSERT(c.selectedLength() == 0);
        FCITX_ASSERT(!c.canCancel());

        // selectCustom splitting a pin: any pin intersecting selection becomes
        // inactive, subsequent pins remain active, and cancel restores it.
        c.clear();
        c.type("wofangan");
        FCITX_ASSERT(c.pinPinyin(2, sylWo));
        FCITX_ASSERT(c.pinnedEnd() == 2);
        c.selectCustom(1, "W");
        FCITX_ASSERT(c.selectedLength() == 1);
        FCITX_ASSERT(c.pinnedEnd() == 1);
        c.cancel();
        FCITX_ASSERT(c.selectedLength() == 0);
        FCITX_ASSERT(c.pinnedEnd() == 2);

        FCITX_ASSERT(c.pinPinyin(3, sylFan));
        FCITX_ASSERT(c.pinnedEnd() == 5);
        c.selectCustom(1, "W");
        FCITX_ASSERT(c.selectedLength() == 1);
        FCITX_ASSERT(c.pinnedEnd() == 5);
        FCITX_ASSERT(c.preedit(PinyinPreeditMode::Pinyin) == "Wo fan gan")
            << c.preedit(PinyinPreeditMode::Pinyin);
        c.cancel();
        FCITX_ASSERT(c.selectedLength() == 0);
        FCITX_ASSERT(c.pinnedEnd() == 5);
        FCITX_ASSERT(c.preedit(PinyinPreeditMode::Pinyin) == "wo fan gan")
            << c.preedit(PinyinPreeditMode::Pinyin);
        FCITX_ASSERT(c.candidateSet().contains("我反感"));
        FCITX_ASSERT(!c.candidateSet().contains("我方案"));

        // Bare initial candidatePinyins() after pinning prefix ("woz" -> z/zh).
        c.clear();
        c.type("woz");
        FCITX_ASSERT(c.pinPinyin(2, sylWo));
        auto candPyZ = c.candidatePinyins();
        FCITX_ASSERT(
            std::ranges::find(candPyZ,
                              std::make_pair<size_t, PinyinSyllable>(
                                  1, PinyinSyllable(PinyinInitial::Z,
                                                    PinyinFinal::Invalid))) !=
            candPyZ.end());
        FCITX_ASSERT(
            std::ranges::find(candPyZ,
                              std::make_pair<size_t, PinyinSyllable>(
                                  1, PinyinSyllable(PinyinInitial::ZH,
                                                    PinyinFinal::Invalid))) !=
            candPyZ.end());

        // Invalid pinyin handling (e.g. 'i' in the middle / pure invalid).
        c.clear();
        c.type("iiii");
        FCITX_ASSERT(c.candidatePinyins().empty());

        c.clear();
        c.type("woihao");
        FCITX_ASSERT(c.candidatePinyins() ==
                     (std::vector<std::pair<size_t, PinyinSyllable>>{
                         {2, sylWo}, {1, sylW}}));
        FCITX_ASSERT(c.pinPinyin(2, sylWo));
        FCITX_ASSERT(c.candidatePinyins().empty());
        FCITX_ASSERT(c.preedit(PinyinPreeditMode::Pinyin) == "wo i hao")
            << c.preedit(PinyinPreeditMode::Pinyin);
        FCITX_ASSERT(c.preedit(PinyinPreeditMode::RawText) == "wo i hao")
            << c.preedit(PinyinPreeditMode::RawText);
        // Typing 'a' right after pinned "wo" repairs "ihao" -> "aihao" while
        // keeping the pin on "wo".
        c.setCursor(2);
        c.type("a");
        FCITX_ASSERT(c.userInput() == "woaihao");
        FCITX_ASSERT(c.canCancel());
        FCITX_ASSERT(
            c.candidatePinyins() ==
            (std::vector<std::pair<size_t, PinyinSyllable>>{
                {2, PinyinSyllable(PinyinInitial::Zero, PinyinFinal::AI)},
                {1, PinyinSyllable(PinyinInitial::Zero, PinyinFinal::A)}}));
        FCITX_ASSERT(c.candidateSet().contains("我爱好"));

        // Pinning "fang" before invalid 'i' ("fangihao"), even when unpinned
        // graph splits as "fan|g|i|hao".
        c.clear();
        c.type("fangihao");
        FCITX_ASSERT(c.pinPinyin(4, sylFang));
        FCITX_ASSERT(c.candidatePinyins().empty());
        FCITX_ASSERT(c.preedit(PinyinPreeditMode::Pinyin) == "fang i hao")
            << c.preedit(PinyinPreeditMode::Pinyin);
        c.cancel();
        FCITX_ASSERT(!c.canCancel());

        // Separator followed by invalid 'i' ("ni'ihao").
        c.clear();
        c.type("ni'ihao");
        FCITX_ASSERT(
            c.pinPinyin(2, PinyinSyllable(PinyinInitial::N, PinyinFinal::I)));
        FCITX_ASSERT(c.candidatePinyins().empty());

        // Separator handling: pinning across separator is rejected, while
        // pinning skips leading separator after previous pin.
        c.clear();
        c.type("xi'an");
        FCITX_ASSERT(
            !c.pinPinyin(3, PinyinSyllable(PinyinInitial::X, PinyinFinal::I)));
        FCITX_ASSERT(
            c.pinPinyin(2, PinyinSyllable(PinyinInitial::X, PinyinFinal::I)));
        FCITX_ASSERT(c.pinnedEnd() == 2);
        auto candPyAfterSep = c.candidatePinyins();
        FCITX_ASSERT(
            candPyAfterSep ==
            (std::vector<std::pair<size_t, PinyinSyllable>>{
                {2, PinyinSyllable(PinyinInitial::Zero, PinyinFinal::AN)},
                {1, PinyinSyllable(PinyinInitial::Zero, PinyinFinal::A)}}));
        FCITX_ASSERT(c.pinPinyin(
            2, PinyinSyllable(PinyinInitial::Zero, PinyinFinal::AN)));
        FCITX_ASSERT(c.pinnedEnd() == 5);
        FCITX_ASSERT(c.candidateSet().contains("西安"));

        // Pruned prefixes: shorter valid prefixes appear after scored graph
        // edges and are deduped by syllable so "sh" does not appear twice.
        c.clear();
        c.type("sha");
        auto candPySha = c.candidatePinyins();
        FCITX_ASSERT(
            candPySha ==
            (std::vector<std::pair<size_t, PinyinSyllable>>{
                {3, PinyinSyllable(PinyinInitial::SH, PinyinFinal::A)},
                {2, PinyinSyllable(PinyinInitial::SH, PinyinFinal::Invalid)},
                {1, PinyinSyllable(PinyinInitial::S, PinyinFinal::Invalid)}}));

        c.clear();
        ime.setFuzzyFlags(PinyinFuzzyFlag::AN_ANG);
        c.type("fangan");
        auto candPyFangAn = c.candidatePinyins();
        FCITX_ASSERT(std::ranges::count_if(candPyFangAn, [&](const auto &p) {
                         return p.second == sylFang;
                     }) == 1);
        FCITX_ASSERT(std::ranges::count_if(candPyFangAn, [&](const auto &p) {
                         return p.second == sylFan;
                     }) == 1);
        FCITX_ASSERT(std::ranges::find(candPyFangAn,
                                       std::pair<size_t, PinyinSyllable>{
                                           4, sylFang}) != candPyFangAn.end());
        FCITX_ASSERT(std::ranges::find(candPyFangAn,
                                       std::pair<size_t, PinyinSyllable>{
                                           3, sylFan}) != candPyFangAn.end());

        // Within in-graph candidates, regular fuzzy (F_H) ranks before
        // Correction (Qwerty f->d/g).
        c.clear();
        auto savedCorrection = ime.correctionProfile();
        ime.setCorrectionProfile(std::make_shared<PinyinCorrectionProfile>(
            BuiltinPinyinCorrectionProfile::Qwerty));
        ime.setFuzzyFlags(PinyinFuzzyFlags{PinyinFuzzyFlag::F_H,
                                           PinyinFuzzyFlag::Correction});
        c.type("fangan");
        auto candPyFuzzyVsCorr = c.candidatePinyins();
        auto posOf = [&](PinyinSyllable syl) {
            return std::ranges::find_if(
                       candPyFuzzyVsCorr,
                       [&](const auto &p) { return p.second == syl; }) -
                   candPyFuzzyVsCorr.begin();
        };
        const PinyinSyllable sylHang(PinyinInitial::H, PinyinFinal::ANG);
        const PinyinSyllable sylHan(PinyinInitial::H, PinyinFinal::AN);
        const PinyinSyllable sylDan(PinyinInitial::D, PinyinFinal::AN);
        const PinyinSyllable sylDang(PinyinInitial::D, PinyinFinal::ANG);
        const auto sz = static_cast<ptrdiff_t>(candPyFuzzyVsCorr.size());
        FCITX_ASSERT(posOf(sylHang) < sz && posOf(sylHan) < sz);
        FCITX_ASSERT(posOf(sylDan) < sz && posOf(sylDang) < sz);
        FCITX_ASSERT(posOf(sylHang) < posOf(sylDan));
        FCITX_ASSERT(posOf(sylHan) < posOf(sylDan));
        FCITX_ASSERT(posOf(sylHang) < posOf(sylDang));
        FCITX_ASSERT(posOf(sylHan) < posOf(sylDang));
        ime.setCorrectionProfile(savedCorrection);
        ime.setFuzzyFlags(PinyinFuzzyFlag::None);

        c.clear();
        c.type("ni");
        FCITX_ASSERT(
            c.candidatePinyins() ==
            (std::vector<std::pair<size_t, PinyinSyllable>>{
                {2, PinyinSyllable(PinyinInitial::N, PinyinFinal::I)},
                {1, PinyinSyllable(PinyinInitial::N, PinyinFinal::Invalid)}}));

        c.clear();
        c.type("xian");
        FCITX_ASSERT(
            c.candidatePinyins() ==
            (std::vector<std::pair<size_t, PinyinSyllable>>{
                {4, PinyinSyllable(PinyinInitial::X, PinyinFinal::IAN)},
                {3, PinyinSyllable(PinyinInitial::X, PinyinFinal::IA)},
                {2, PinyinSyllable(PinyinInitial::X, PinyinFinal::I)},
                {1, PinyinSyllable(PinyinInitial::X, PinyinFinal::Invalid)}}));

        c.clear();
        c.type("shuang");
        auto candPyShuang = c.candidatePinyins();
        FCITX_ASSERT(
            candPyShuang ==
            (std::vector<std::pair<size_t, PinyinSyllable>>{
                {6, PinyinSyllable(PinyinInitial::SH, PinyinFinal::UANG)},
                {5, PinyinSyllable(PinyinInitial::SH, PinyinFinal::UAN)},
                {4, PinyinSyllable(PinyinInitial::SH, PinyinFinal::UA)},
                {3, PinyinSyllable(PinyinInitial::SH, PinyinFinal::U)},
                {2, PinyinSyllable(PinyinInitial::SH, PinyinFinal::Invalid)},
                {1, PinyinSyllable(PinyinInitial::S, PinyinFinal::Invalid)}}));

        // Pinning a longer raw segment to a shorter multibyte syllable ("lü")
        // must clamp cursor by UTF-8 character count rather than byte size.
        c.clear();
        c.type("lvva");
        FCITX_ASSERT(
            c.pinPinyin(3, PinyinSyllable(PinyinInitial::L, PinyinFinal::V)));
        c.setCursor(3);
        auto lvPreedit = c.preeditWithCursor(PinyinPreeditMode::Pinyin);
        FCITX_ASSERT(lvPreedit.first == "lü a" && lvPreedit.second == 3)
            << lvPreedit.first << " " << lvPreedit.second;
        // Cache-only invalidation (setMaxSentenceLength) must preserve pinned
        // preedit rendering.
        c.setMaxSentenceLength(10);
        auto lvPreeditAfterCacheClear =
            c.preeditWithCursor(PinyinPreeditMode::Pinyin);
        FCITX_ASSERT(lvPreeditAfterCacheClear.first == "lü a" &&
                     lvPreeditAfterCacheClear.second == 3)
            << lvPreeditAfterCacheClear.first << " "
            << lvPreeditAfterCacheClear.second;
        c.setMaxSentenceLength(-1);

        // Fuzzy cache isolation with identical SegmentGraph topology.
        c.clear();
        ime.setFuzzyFlags(PinyinFuzzyFlag::S_SH);
        c.type("shi");
        auto candPyShi = c.candidatePinyins();
        FCITX_ASSERT(std::ranges::find(
                         candPyShi, std::make_pair<size_t, PinyinSyllable>(
                                        3, PinyinSyllable(PinyinInitial::SH,
                                                          PinyinFinal::I))) !=
                     candPyShi.end());
        FCITX_ASSERT(std::ranges::find(
                         candPyShi, std::make_pair<size_t, PinyinSyllable>(
                                        3, PinyinSyllable(PinyinInitial::S,
                                                          PinyinFinal::I))) !=
                     candPyShi.end());
        FCITX_ASSERT(c.candidateSet().contains("是"));
        FCITX_ASSERT(c.candidateSet().contains("四"));
        FCITX_ASSERT(
            c.pinPinyin(3, PinyinSyllable(PinyinInitial::SH, PinyinFinal::I)));
        FCITX_ASSERT(c.candidateSet().contains("是"));
        FCITX_ASSERT(!c.candidateSet().contains("四"));
        c.cancel();
        FCITX_ASSERT(c.candidateSet().contains("是"));
        FCITX_ASSERT(c.candidateSet().contains("四"));
        FCITX_ASSERT(
            c.pinPinyin(3, PinyinSyllable(PinyinInitial::S, PinyinFinal::I)));
        FCITX_ASSERT(c.candidateSet().contains("四"));
        FCITX_ASSERT(!c.candidateSet().contains("是"));
        c.clear();

        // Candidate pinyin scoring after a leading separator must preserve
        // lattice scores (same order as without separator).
        c.type("wosi");
        FCITX_ASSERT(
            c.pinPinyin(2, PinyinSyllable(PinyinInitial::W, PinyinFinal::O)));
        auto candPyWoSi = c.candidatePinyins();
        c.clear();
        c.type("wo'si");
        FCITX_ASSERT(
            c.pinPinyin(2, PinyinSyllable(PinyinInitial::W, PinyinFinal::O)));
        auto candPyWoSepSi = c.candidatePinyins();
        FCITX_ASSERT(candPyWoSepSi == candPyWoSi);
        FCITX_ASSERT(
            !candPyWoSepSi.empty() &&
            candPyWoSepSi.front() ==
                std::pair<size_t, PinyinSyllable>(
                    2, PinyinSyllable(PinyinInitial::SH, PinyinFinal::I)));
        c.clear();

        // Cursor at the end of a pinned segment whose displayed syllable is
        // longer than the raw segment must map to the end of that syllable.
        c.type("sihao");
        FCITX_ASSERT(
            c.pinPinyin(2, PinyinSyllable(PinyinInitial::SH, PinyinFinal::I)));
        c.setCursor(2);
        auto shiPreedit = c.preeditWithCursor(PinyinPreeditMode::Pinyin);
        FCITX_ASSERT(shiPreedit.first == "shi hao" && shiPreedit.second == 3)
            << shiPreedit.first << " " << shiPreedit.second;
        c.clear();

        // Shuangpin pinning and cursor mapping in preeditWithCursor.
        ime.setShuangpinProfile(std::make_shared<ShuangpinProfile>(
            ShuangpinBuiltinProfile::Ziranma));
        ime.setFuzzyFlags(PinyinFuzzyFlag::L_N);
        c.setUseShuangpin(true);
        FCITX_ASSERT(c.useShuangpin());
        c.type("ni");
        FCITX_ASSERT(c.candidateSet().contains("你"));
        FCITX_ASSERT(c.candidateSet().contains("里"));
        FCITX_ASSERT(
            c.pinPinyin(2, PinyinSyllable(PinyinInitial::N, PinyinFinal::I)));
        FCITX_ASSERT(c.candidateSet().contains("你"));
        FCITX_ASSERT(!c.candidateSet().contains("里"));
        auto spPreedit = c.preeditWithCursor(PinyinPreeditMode::Pinyin);
        FCITX_ASSERT(spPreedit.first == "ni" && spPreedit.second == 2)
            << spPreedit.first << " " << spPreedit.second;
        c.clear();

        // Shuangpin cursor at the end of a 1-byte pinned segment expanding to
        // a multi-byte syllable.
        c.type("va");
        FCITX_ASSERT(
            c.pinPinyin(1, PinyinSyllable(PinyinInitial::ZH, PinyinFinal::A)));
        c.setCursor(1);
        auto spPinPreedit = c.preeditWithCursor(PinyinPreeditMode::Pinyin);
        FCITX_ASSERT(spPinPreedit.first == "zha a" && spPinPreedit.second == 3)
            << spPinPreedit.first << " " << spPinPreedit.second;
        auto spPinInfo = c.preeditInfo(PinyinPreeditMode::Pinyin);
        FCITX_ASSERT(spPinInfo.text() == "zha a" && spPinInfo.cursor() == 3 &&
                     spPinInfo.pinnedRange() ==
                         (std::pair<size_t, size_t>{0, 3}));
        auto spPinRawInfo = c.preeditInfo(PinyinPreeditMode::RawText);
        FCITX_ASSERT(
            spPinRawInfo.text() == "v a" && spPinRawInfo.cursor() == 1 &&
            spPinRawInfo.pinnedRange() == (std::pair<size_t, size_t>{0, 1}));

        // PinyinPreedit value semantics and preeditInfo() coverage.
        {
            PinyinPreedit defaultPreedit;
            FCITX_ASSERT(defaultPreedit.text().empty());
            FCITX_ASSERT(defaultPreedit.cursor() == 0);
            FCITX_ASSERT(defaultPreedit.pinnedRange() ==
                         (std::pair<size_t, size_t>{0, 0}));

            PinyinPreedit copied(spPinInfo);
            FCITX_ASSERT(copied.text() == "zha a" && copied.cursor() == 3 &&
                         copied.pinnedRange() ==
                             (std::pair<size_t, size_t>{0, 3}));

            PinyinPreedit assigned;
            assigned = copied;
            FCITX_ASSERT(assigned.text() == "zha a" && assigned.cursor() == 3 &&
                         assigned.pinnedRange() ==
                             (std::pair<size_t, size_t>{0, 3}));

            PinyinPreedit moved(std::move(copied));
            FCITX_ASSERT(moved.text() == "zha a" && moved.cursor() == 3 &&
                         moved.pinnedRange() ==
                             (std::pair<size_t, size_t>{0, 3}));

            // Copy-assigning back into a moved-from PinyinPreedit.
            copied = moved;
            FCITX_ASSERT(copied.text() == "zha a" && copied.cursor() == 3 &&
                         copied.pinnedRange() ==
                             (std::pair<size_t, size_t>{0, 3}));

            PinyinPreedit moveAssigned;
            moveAssigned = std::move(moved);
            FCITX_ASSERT(moveAssigned.text() == "zha a" &&
                         moveAssigned.cursor() == 3 &&
                         moveAssigned.pinnedRange() ==
                             (std::pair<size_t, size_t>{0, 3}));
        }

        c.clear();
        c.setUseShuangpin(false);
        ime.setFuzzyFlags(PinyinFuzzyFlag::None);

        // Empty context.
        {
            auto info = c.preeditInfo();
            FCITX_ASSERT(info.text().empty());
            FCITX_ASSERT(info.cursor() == 0);
            FCITX_ASSERT(info.pinnedRange() ==
                         (std::pair<size_t, size_t>{0, 0}));
        }

        // Unpinned, single pin, multi-pin, selection + pin, and LIFO cancel.
        c.type("wofangan");
        {
            auto info = c.preeditInfo(PinyinPreeditMode::Pinyin);
            auto withCursor = c.preeditWithCursor(PinyinPreeditMode::Pinyin);
            FCITX_ASSERT(info.text() == withCursor.first);
            FCITX_ASSERT(info.cursor() == withCursor.second);
            FCITX_ASSERT(info.pinnedRange() ==
                         (std::pair<size_t, size_t>{0, 0}));
        }

        FCITX_ASSERT(c.pinPinyin(2, sylWo));
        {
            auto info = c.preeditInfo(PinyinPreeditMode::Pinyin);
            FCITX_ASSERT(info.pinnedRange() ==
                         (std::pair<size_t, size_t>{0, 2}));
            FCITX_ASSERT(info.text().substr(0, 2) == "wo");
        }

        FCITX_ASSERT(c.pinPinyin(3, sylFan));
        {
            auto info = c.preeditInfo(PinyinPreeditMode::Pinyin);
            FCITX_ASSERT(info.text() == "wo fan gan");
            FCITX_ASSERT(info.cursor() == 10);
            FCITX_ASSERT(info.pinnedRange() ==
                         (std::pair<size_t, size_t>{0, 6}));
        }

        woIdx = 0;
        for (; woIdx < c.candidates().size(); ++woIdx) {
            if (c.candidates()[woIdx].toString() == "我") {
                break;
            }
        }
        FCITX_ASSERT(woIdx < c.candidates().size());
        c.select(woIdx);
        {
            auto info = c.preeditInfo(PinyinPreeditMode::Pinyin);
            const size_t woBytes = std::string("我").size();
            FCITX_ASSERT(info.text() == "我fan gan");
            FCITX_ASSERT(info.cursor() == info.text().size());
            FCITX_ASSERT(info.pinnedRange() ==
                         (std::pair<size_t, size_t>{woBytes, woBytes + 3}));
        }

        FCITX_ASSERT(c.pinPinyin(3, sylGan));
        {
            auto info = c.preeditInfo(PinyinPreeditMode::Pinyin);
            const size_t woBytes = std::string("我").size();
            FCITX_ASSERT(info.text() == "我fan gan");
            FCITX_ASSERT(info.pinnedRange() ==
                         (std::pair<size_t, size_t>{woBytes, woBytes + 7}));
        }

        // LIFO cancel updates pinnedRange() step by step.
        c.cancel();
        {
            auto info = c.preeditInfo(PinyinPreeditMode::Pinyin);
            const size_t woBytes = std::string("我").size();
            FCITX_ASSERT(info.text() == "我fan gan");
            FCITX_ASSERT(info.pinnedRange() ==
                         (std::pair<size_t, size_t>{woBytes, woBytes + 3}));
        }
        c.cancel();
        {
            auto info = c.preeditInfo(PinyinPreeditMode::Pinyin);
            FCITX_ASSERT(info.text() == "wo fan gan");
            FCITX_ASSERT(info.pinnedRange() ==
                         (std::pair<size_t, size_t>{0, 6}));
        }
        c.cancel();
        {
            auto info = c.preeditInfo(PinyinPreeditMode::Pinyin);
            FCITX_ASSERT(info.pinnedRange() ==
                         (std::pair<size_t, size_t>{0, 2}));
        }
        c.cancel();
        {
            auto info = c.preeditInfo(PinyinPreeditMode::Pinyin);
            FCITX_ASSERT(info.pinnedRange() ==
                         (std::pair<size_t, size_t>{0, 0}));
        }

        // Fully selected clears active pinned range.
        FCITX_ASSERT(c.pinPinyin(2, sylWo));
        FCITX_ASSERT(c.pinPinyin(3, sylFan));
        c.select(0);
        FCITX_ASSERT(c.selected());
        {
            auto info = c.preeditInfo(PinyinPreeditMode::Pinyin);
            FCITX_ASSERT(info.text() == c.selectedSentence());
            FCITX_ASSERT(info.cursor() == info.text().size());
            FCITX_ASSERT(info.pinnedRange() ==
                         (std::pair<size_t, size_t>{0, 0}));
        }

        // selectCustom splitting a pin leaves a gap before the remaining pin.
        c.clear();
        c.type("wofangan");
        FCITX_ASSERT(c.pinPinyin(2, sylWo));
        c.selectCustom(1, "W");
        FCITX_ASSERT(c.preeditInfo(PinyinPreeditMode::Pinyin).pinnedRange() ==
                     (std::pair<size_t, size_t>{0, 0}));
        c.cancel();
        FCITX_ASSERT(c.pinPinyin(3, sylFan));
        c.selectCustom(1, "W");
        {
            auto info = c.preeditInfo(PinyinPreeditMode::Pinyin);
            FCITX_ASSERT(info.text() == "Wo fan gan");
            FCITX_ASSERT(info.pinnedRange() ==
                         (std::pair<size_t, size_t>{3, 6}));
        }

        // Separators between pins and before pins.
        c.clear();
        c.type("xi'an");
        FCITX_ASSERT(
            c.pinPinyin(2, PinyinSyllable(PinyinInitial::X, PinyinFinal::I)));
        {
            auto info = c.preeditInfo(PinyinPreeditMode::Pinyin);
            FCITX_ASSERT(info.text() == "xi ' an");
            FCITX_ASSERT(info.pinnedRange() ==
                         (std::pair<size_t, size_t>{0, 2}));
        }
        FCITX_ASSERT(c.pinPinyin(
            2, PinyinSyllable(PinyinInitial::Zero, PinyinFinal::AN)));
        {
            auto info = c.preeditInfo(PinyinPreeditMode::Pinyin);
            FCITX_ASSERT(info.text() == "xi ' an");
            FCITX_ASSERT(info.pinnedRange() ==
                         (std::pair<size_t, size_t>{0, 7}));
        }

        c.clear();
        c.type("wo'fangan");
        woIdx = 0;
        for (; woIdx < c.candidates().size(); ++woIdx) {
            if (c.candidates()[woIdx].toString() == "我") {
                break;
            }
        }
        FCITX_ASSERT(woIdx < c.candidates().size());
        c.select(woIdx);
        FCITX_ASSERT(c.pinPinyin(3, sylFan));
        {
            auto info = c.preeditInfo(PinyinPreeditMode::Pinyin);
            const size_t woBytes = std::string("我").size();
            FCITX_ASSERT(info.text() == "我' fan gan") << info.text();
            FCITX_ASSERT(info.pinnedRange() ==
                         (std::pair<size_t, size_t>{woBytes + 2, woBytes + 5}));
        }

        // Multibyte pinned display ("lü") and RawText vs Pinyin + default mode.
        c.clear();
        c.type("lvva");
        FCITX_ASSERT(
            c.pinPinyin(3, PinyinSyllable(PinyinInitial::L, PinyinFinal::V)));
        c.setCursor(3);
        {
            auto info = c.preeditInfo(PinyinPreeditMode::Pinyin);
            FCITX_ASSERT(info.text() == "lü a" && info.cursor() == 3 &&
                         info.pinnedRange() ==
                             (std::pair<size_t, size_t>{0, 3}));
            auto rawInfo = c.preeditInfo(PinyinPreeditMode::RawText);
            FCITX_ASSERT(rawInfo.text() == "lvv a" && rawInfo.cursor() == 3 &&
                         rawInfo.pinnedRange() ==
                             (std::pair<size_t, size_t>{0, 3}));
        }

        c.clear();
        ime.setFuzzyFlags(PinyinFuzzyFlag::S_SH);
        auto savedPreeditMode = ime.preeditMode();
        c.type("sihao");
        FCITX_ASSERT(
            c.pinPinyin(2, PinyinSyllable(PinyinInitial::SH, PinyinFinal::I)));
        c.setCursor(2);
        {
            auto pyInfo = c.preeditInfo(PinyinPreeditMode::Pinyin);
            FCITX_ASSERT(pyInfo.text() == "shi hao" && pyInfo.cursor() == 3 &&
                         pyInfo.pinnedRange() ==
                             (std::pair<size_t, size_t>{0, 3}));
            auto rawInfo = c.preeditInfo(PinyinPreeditMode::RawText);
            FCITX_ASSERT(rawInfo.text() == "si hao" && rawInfo.cursor() == 2 &&
                         rawInfo.pinnedRange() ==
                             (std::pair<size_t, size_t>{0, 2}));

            ime.setPreeditMode(PinyinPreeditMode::Pinyin);
            c.type("sihao");
            FCITX_ASSERT(c.pinPinyin(
                2, PinyinSyllable(PinyinInitial::SH, PinyinFinal::I)));
            c.setCursor(2);
            auto defPyInfo = c.preeditInfo();
            FCITX_ASSERT(defPyInfo.text() == pyInfo.text() &&
                         defPyInfo.cursor() == pyInfo.cursor() &&
                         defPyInfo.pinnedRange() == pyInfo.pinnedRange());

            ime.setPreeditMode(PinyinPreeditMode::RawText);
            c.type("sihao");
            FCITX_ASSERT(c.pinPinyin(
                2, PinyinSyllable(PinyinInitial::SH, PinyinFinal::I)));
            c.setCursor(2);
            auto defRawInfo = c.preeditInfo();
            FCITX_ASSERT(defRawInfo.text() == rawInfo.text() &&
                         defRawInfo.cursor() == rawInfo.cursor() &&
                         defRawInfo.pinnedRange() == rawInfo.pinnedRange());
        }
        ime.setPreeditMode(savedPreeditMode);

        c.clear();
        c.setUseShuangpin(false);
        ime.setFuzzyFlags(savedFlags);
    }

    // 2D keyboard geometry, per-key weighted typing, dynamic cache isolation,
    // and unified Shuangpin weighted correction.
    {
        auto savedFlags = ime.fuzzyFlags();
        auto savedCorrection = ime.correctionProfile();
        auto savedSp = ime.shuangpinProfile();
        auto savedScale = ime.correctionPenaltyScale();

        // 1. PinyinCorrectionProfile 2D layout geometry & candidatesAt().
        auto qwerty2D = std::make_shared<PinyinCorrectionProfile>(
            BuiltinPinyinCorrectionProfile::Qwerty2D);
        auto fCands = qwerty2D->candidates('f');
        FCITX_ASSERT(!fCands.empty() && fCands[0].key == 'f');
        auto weightOf = [](std::span<const PinyinKeyCandidate> list,
                           char ch) -> float {
            auto iter = std::ranges::find(list, ch, &PinyinKeyCandidate::key);
            return iter == list.end() ? -1.0F : iter->weight;
        };
        // Horizontal neighbor (d=1.0) > vertical (r, d=1.03) > diagonal (v,
        // d=1.12) > farther diagonal (t, d=1.25).
        FCITX_ASSERT(weightOf(fCands, 'd') > weightOf(fCands, 'r'));
        FCITX_ASSERT(weightOf(fCands, 'r') > weightOf(fCands, 'v'));
        FCITX_ASSERT(weightOf(fCands, 'v') > weightOf(fCands, 't'));
        FCITX_ASSERT(weightOf(fCands, 't') > 0.0F);

        // Touch coordinate halfway between 'a' (0.25, 1) and 's' (1.25, 1).
        auto borderCands = qwerty2D->candidatesAt(0.80F, 1.0F);
        FCITX_ASSERT(borderCands.size() >= 2);
        FCITX_ASSERT(borderCands[0].key == 's');
        FCITX_ASSERT(borderCands[1].key == 'a');
        FCITX_ASSERT(borderCands[1].weight / borderCands[0].weight > 0.4F);

        // 2. Vertical 2D correction in Full Pinyin ("zhlngguo" -> "中国",
        // 'l' directly below 'o') works with Qwerty2D, not horizontal Qwerty.
        auto qwerty1D = std::make_shared<PinyinCorrectionProfile>(
            BuiltinPinyinCorrectionProfile::Qwerty);
        ime.setFuzzyFlags(PinyinFuzzyFlag::Correction);
        ime.setCorrectionProfile(qwerty1D);
        c.clear();
        c.type("zhlngguo");
        FCITX_ASSERT(!c.candidateSet().contains("中国"));

        ime.setCorrectionProfile(qwerty2D);
        c.clear();
        c.type("zhlngguo");
        checkCandidateSet(c);
        FCITX_ASSERT(c.candidateSet().contains("中国")) << c.sentence();

        // 3. Per-key dynamic weights via type(primary, candidates) without any
        // correctionProfile set, and verifying no stale LRU cache across
        // differing weights on the exact same string ("nihap").
        ime.setCorrectionProfile(nullptr);
        c.clear();
        c.type("niha");
        const std::array<PinyinKeyCandidate, 2> borderlinePO = {
            {{'p', 0.52F}, {'o', 0.48F}}};
        FCITX_ASSERT(c.type('p', borderlinePO));
        checkCandidateSet(c);
        FCITX_ASSERT(c.candidateSet().contains("你好")) << c.sentence();
        auto findScore = [&](const std::string &word) -> float {
            for (const auto &cand : c.candidates()) {
                if (cand.toString() == word) {
                    return cand.score();
                }
            }
            FCITX_ASSERT(false) << "Missing candidate: " << word;
            return 0.0F;
        };
        const float borderlineScore = findScore("你好");

        // Same string "nihap", now strongly centered on 'p': score for "你好"
        // must drop significantly (proving cache didn't return stale score).
        c.clear();
        c.type("niha");
        const std::array<PinyinKeyCandidate, 2> confidentP = {
            {{'p', 0.99F}, {'o', 0.01F}}};
        FCITX_ASSERT(c.type('p', confidentP));
        const float confidentScore = findScore("你好");
        FCITX_ASSERT(confidentScore < borderlineScore - 1.5F)
            << "borderline=" << borderlineScore
            << " confident=" << confidentScore;

        // Mid-sentence clearMatchState() must not reuse tokens of live dynamic
        // keys: typing a second dynamic key after setMaxSentenceLength() must
        // receive a distinct token so the two segments do not collide in cache.
        c.clear();
        c.type("niha");
        FCITX_ASSERT(c.type('p', borderlinePO));
        c.type("niha");
        FCITX_ASSERT(c.type('p', borderlinePO));
        const float bothBorderlineScore = findScore("你好你好");

        c.clear();
        c.type("niha");
        FCITX_ASSERT(c.type('p', borderlinePO));
        c.setMaxSentenceLength(30);
        c.type("niha");
        FCITX_ASSERT(c.type('p', confidentP));
        const float mixedScore = findScore("你好你好");
        FCITX_ASSERT(mixedScore < bothBorderlineScore - 1.5F)
            << "mixed=" << mixedScore
            << " bothBorderline=" << bothBorderlineScore;
        c.setMaxSentenceLength(-1);

        // Mid-sentence setMaxSentenceLength() must keep segs_/lattice_ and
        // matchState_ in sync so cross-boundary multi-syllable words still
        // match when typing continues.
        c.clear();
        c.type("zhong");
        c.setMaxSentenceLength(30);
        c.type("guo");
        FCITX_ASSERT(c.candidateSet().contains("中国")) << c.sentence();
        c.setMaxSentenceLength(-1);

        // Switching shuangpin mode while fully selected must also clear stale
        // segs_/lattice_ before subsequent typing continues.
        c.clear();
        c.type("ni");
        c.select(0);
        FCITX_ASSERT(c.selected());
        c.setUseShuangpin(true);
        c.setUseShuangpin(false);
        c.type("hao");
        FCITX_ASSERT(c.candidateSet().contains("好")) << c.sentence();

        // Explicit zero-cost lowercase candidates override uppercase or
        // non-letter primary characters during segmentation and inner splits.
        c.clear();
        const std::array<PinyinKeyCandidate, 1> explicitN = {{{'n', 1.0F}}};
        FCITX_ASSERT(c.type('X', explicitN));
        c.type("ihao");
        FCITX_ASSERT(c.candidateSet().contains("你好")) << c.sentence();

        c.clear();
        c.type("xian");
        const std::array<PinyinKeyCandidate, 1> explicitG = {{{'g', 1.0F}}};
        FCITX_ASSERT(c.type('1', explicitG));
        c.type("ong");
        FCITX_ASSERT(c.candidateSet().contains("仙公") ||
                     c.candidateSet().contains("先公") ||
                     c.candidateSet().contains("线公"))
            << c.sentence();

        ime.setFuzzyFlags(
            {PinyinFuzzyFlag::Correction, PinyinFuzzyFlag::Inner});
        c.clear();
        const std::array<PinyinKeyCandidate, 1> explicitX = {{{'x', 1.0F}}};
        FCITX_ASSERT(c.type('1', explicitX));
        c.type("ian");
        FCITX_ASSERT(c.candidateSet().contains("西安")) << c.sentence();

        // Extreme dynamic weight ratios must not underflow to -inf cost.
        c.clear();
        const std::array<PinyinKeyCandidate, 2> extremeRatio = {
            {{'x', 1e30F}, {'n', 1e-20F}}};
        FCITX_ASSERT(c.type('x', extremeRatio));
        c.type("ihao");
        FCITX_ASSERT(!c.candidates().empty());
        for (const auto &cand : c.candidates()) {
            FCITX_ASSERT(std::isfinite(cand.score()));
        }

        // Tied zero-cost lowercase candidates emit Letter syllables for all
        // tied keys when PinyinFuzzyFlag::Letter is enabled.
        ime.setFuzzyFlags(
            {PinyinFuzzyFlag::Correction, PinyinFuzzyFlag::Letter});
        c.clear();
        const std::array<PinyinKeyCandidate, 2> tiedAB = {
            {{'a', 1.0F}, {'b', 1.0F}}};
        FCITX_ASSERT(c.type('a', tiedAB));
        const auto tiedPinyins = c.candidatePinyins();
        const std::pair<size_t, PinyinSyllable> letterA{
            1, PinyinSyllable(PinyinInitial::Zero, PinyinFinal::Letter_A)};
        const std::pair<size_t, PinyinSyllable> letterB{
            1, PinyinSyllable(PinyinInitial::Zero, PinyinFinal::Letter_B)};
        FCITX_ASSERT(std::ranges::find(tiedPinyins, letterA) !=
                     tiedPinyins.end());
        FCITX_ASSERT(std::ranges::find(tiedPinyins, letterB) !=
                     tiedPinyins.end());
        ime.setFuzzyFlags(PinyinFuzzyFlag::Correction);

        // 4. Explicit per-key candidates override correctionProfile fallback.
        ime.setCorrectionProfile(qwerty2D);
        c.clear();
        c.type("zh");
        const std::array<PinyinKeyCandidate, 1> exactLOnly = {{{'l', 1.0F}}};
        FCITX_ASSERT(c.type('l', exactLOnly));
        c.type("ngguo");
        FCITX_ASSERT(!c.candidateSet().contains("中国"));

        // 5. Mid-buffer cursor erase + weighted insert keeps weights aligned,
        // and out-of-range erase is a no-op that preserves metadata alignment.
        ime.setCorrectionProfile(nullptr);
        c.clear();
        c.type("nihao");
        c.erase(1, 6);
        c.erase(4, 2);
        FCITX_ASSERT(c.userInput() == "nihao");
        FCITX_ASSERT(c.type('a'));
        FCITX_ASSERT(c.userInput() == "nihaoa");

        c.clear();
        c.type("niha");
        FCITX_ASSERT(c.type('p', borderlinePO));
        FCITX_ASSERT(c.type('p', confidentP));
        // Erase index 4 (borderlinePO) so index 4 becomes the shifted
        // confidentP on the exact same string prefix "nihap": lattice must not
        // reuse the stale borderlinePO score.
        c.erase(4, 5);
        FCITX_ASSERT(c.userInput() == "nihap");
        const float shiftedConfidentScore = findScore("你好");
        FCITX_ASSERT(std::abs(shiftedConfidentScore - confidentScore) < 1e-4F)
            << "shifted=" << shiftedConfidentScore
            << " expected=" << confidentScore;

        // Inserting a same-char key at index 4 shifts confidentP to index 5
        // and puts borderlinePO at index 4.
        c.setCursor(4);
        FCITX_ASSERT(c.type('p', borderlinePO));
        c.erase(5, 6);
        FCITX_ASSERT(c.userInput() == "nihap");
        const float reinsertedBorderlineScore = findScore("你好");
        FCITX_ASSERT(std::abs(reinsertedBorderlineScore - borderlineScore) <
                     1e-4F)
            << "reinserted=" << reinsertedBorderlineScore
            << " expected=" << borderlineScore;

        c.clear();
        c.type("zhlngguo");
        c.erase(2, 3); // now "zhngguo"
        c.setCursor(2);
        const std::array<PinyinKeyCandidate, 2> borderlineLO = {
            {{'l', 0.55F}, {'o', 0.45F}}};
        FCITX_ASSERT(c.type('l', borderlineLO));
        FCITX_ASSERT(c.userInput() == "zhlngguo");
        FCITX_ASSERT(c.candidateSet().contains("中国")) << c.sentence();

        // 6. correctionPenaltyScale scales the log10 penalty linearly.
        ime.setCorrectionPenaltyScale(2.0F);
        c.clear();
        c.type("niha");
        const std::array<PinyinKeyCandidate, 2> midPO = {
            {{'p', 0.9F}, {'o', 0.1F}}};
        FCITX_ASSERT(c.type('p', midPO));
        const float scaled2Score = findScore("你好");

        ime.setCorrectionPenaltyScale(0.5F);
        c.clear();
        c.type("niha");
        FCITX_ASSERT(c.type('p', midPO));
        const float scaledHalfScore = findScore("你好");
        FCITX_ASSERT(scaledHalfScore > scaled2Score + 1.0F)
            << "scale0.5=" << scaledHalfScore << " scale2=" << scaled2Score;
        ime.setCorrectionPenaltyScale(savedScale);

        // 7. Unified Shuangpin weighted correction (plain Xiaohe without
        // pre-baked correctionProfile).
        ime.setShuangpinProfile(std::make_shared<ShuangpinProfile>(
            ShuangpinBuiltinProfile::Xiaohe));
        c.setUseShuangpin(true);
        ime.setCorrectionProfile(qwerty2D);
        c.clear();
        // Horizontal typo (n -> b for Xiaohe "lb" = lin).
        c.type("bkqiln");
        checkCandidateSet(c);
        FCITX_ASSERT(c.candidateSet().contains("冰淇淋")) << c.sentence();

        // Vertical 2D typo (g is diagonally above b in Qwerty2D).
        c.clear();
        c.type("bkqilg");
        checkCandidateSet(c);
        FCITX_ASSERT(c.candidateSet().contains("冰淇淋")) << c.sentence();

        // Dynamic per-key touch weights in Shuangpin without correctionProfile.
        ime.setCorrectionProfile(nullptr);
        c.clear();
        c.type("bkqil");
        const std::array<PinyinKeyCandidate, 2> spTouchXB = {
            {{'x', 0.55F}, {'b', 0.45F}}};
        FCITX_ASSERT(c.type('x', spTouchXB));
        checkCandidateSet(c);
        FCITX_ASSERT(c.candidateSet().contains("冰淇淋")) << c.sentence();

        // Explicit singleton Shuangpin candidates override PinyinIME's
        // correctionProfile so exact keys do not trigger correction.
        ime.setCorrectionProfile(qwerty1D);
        c.clear();
        c.type("bkqiln");
        checkCandidateSet(c);
        FCITX_ASSERT(c.candidateSet().contains("冰淇淋")) << c.sentence();

        c.clear();
        c.type("bkqi");
        const std::array<PinyinKeyCandidate, 1> exactSpL = {{{'l', 1.0F}}};
        const std::array<PinyinKeyCandidate, 1> exactSpN = {{{'n', 1.0F}}};
        FCITX_ASSERT(c.type('l', exactSpL));
        FCITX_ASSERT(c.type('n', exactSpN));
        FCITX_ASSERT(!c.candidateSet().contains("冰淇淋")) << c.sentence();

        // 8. Non-letter Shuangpin key (';' = ing in MS Shuangpin): exact input
        // with Qwerty2D and bidirectional correction with a custom profile.
        ime.setShuangpinProfile(
            std::make_shared<ShuangpinProfile>(ShuangpinBuiltinProfile::MS));
        ime.setCorrectionProfile(qwerty2D);
        c.clear();
        c.type("bzj;");
        checkCandidateSet(c);
        FCITX_ASSERT(c.candidateSet().contains("北京")) << c.sentence();

        auto semiProfile = std::make_shared<PinyinCorrectionProfile>(
            std::unordered_map<char, std::vector<char>>{{';', {'l'}},
                                                        {'l', {';'}}});
        ime.setCorrectionProfile(semiProfile);
        c.clear();
        c.type("bzjl");
        checkCandidateSet(c);
        FCITX_ASSERT(c.candidateSet().contains("北京")) << c.sentence();

        c.clear();
        c.type("uhh;");
        checkCandidateSet(c);
        FCITX_ASSERT(c.candidateSet().contains("上海")) << c.sentence();

        // 9. Bare-initial correction appears in candidatePinyins() only and
        // does not participate in dictionary search.
        using CandPinyins = std::vector<std::pair<size_t, PinyinSyllable>>;
        auto syl = [](PinyinInitial i, PinyinFinal f = PinyinFinal::Invalid) {
            return PinyinSyllable(i, f);
        };

        c.clear();
        c.setUseShuangpin(false);
        ime.setCorrectionProfile(qwerty1D);
        ime.setFuzzyFlags(PinyinFuzzyFlag::Correction);

        // Single bare initial: "b" -> exact "b", corrected bare initial "n"
        // (Qwerty1D neighbor of 'b'), while search does not return "你".
        c.type("b");
        FCITX_ASSERT(!c.candidateSet().contains("你"));
        FCITX_ASSERT(c.candidatePinyins() ==
                     (CandPinyins{{1, syl(PinyinInitial::B)},
                                  {1, syl(PinyinInitial::N)}}));
        // Pinning the corrected bare initial enables matching "你".
        FCITX_ASSERT(c.pinPinyin(1, syl(PinyinInitial::N)));
        FCITX_ASSERT(c.candidateSet().contains("你"));

        // Two-char bare initial correction: "ah" (a->s on Qwerty1D) produces
        // {2, SH} consuming both bytes, beating fuzzy {1, SH}.
        c.clear();
        c.type("ah");
        FCITX_ASSERT(c.candidatePinyins() ==
                     (CandPinyins{{1, syl(PinyinInitial::Zero, PinyinFinal::A)},
                                  {2, syl(PinyinInitial::SH)},
                                  {1, syl(PinyinInitial::S)}}));
        FCITX_ASSERT(c.pinPinyin(2, syl(PinyinInitial::SH)));
        FCITX_ASSERT(c.pinnedEnd() == 2);
        FCITX_ASSERT(c.candidateSet().contains("是"));

        // Separator prevents crossing '\'' for 2-char bare initial correction.
        c.clear();
        c.type("a'h");
        FCITX_ASSERT(c.candidatePinyins() ==
                     (CandPinyins{{1, syl(PinyinInitial::Zero, PinyinFinal::A)},
                                  {1, syl(PinyinInitial::S)},
                                  {1, syl(PinyinInitial::SH)}}));

        // Non-graph prefixes in "bai" emit both complete-syllable corrections
        // ({2, na}) and bare-initial corrections ({1, n}) after in-graph and
        // exact pruned prefixes.
        c.clear();
        c.type("bai");
        FCITX_ASSERT(c.candidatePinyins() ==
                     (CandPinyins{{3, syl(PinyinInitial::B, PinyinFinal::AI)},
                                  {3, syl(PinyinInitial::B, PinyinFinal::AO)},
                                  {3, syl(PinyinInitial::N, PinyinFinal::AI)},
                                  {2, syl(PinyinInitial::B, PinyinFinal::A)},
                                  {1, syl(PinyinInitial::B)},
                                  {2, syl(PinyinInitial::N, PinyinFinal::A)},
                                  {1, syl(PinyinInitial::N)}}))
            << c.candidatePinyins();

        // Dynamic per-key weights order corrected bare initials by weight and
        // still do not participate in search.
        ime.setCorrectionProfile(nullptr);
        c.clear();
        const std::array<PinyinKeyCandidate, 3> weightedXNM = {
            {{'x', 1.0F}, {'n', 0.5F}, {'m', 0.2F}}};
        FCITX_ASSERT(c.type('x', weightedXNM));
        FCITX_ASSERT(!c.candidateSet().contains("你"));
        FCITX_ASSERT(c.candidatePinyins() ==
                     (CandPinyins{{1, syl(PinyinInitial::X)},
                                  {1, syl(PinyinInitial::N)},
                                  {1, syl(PinyinInitial::M)}}));

        // When Correction flag is disabled, corrected bare initials are not
        // returned.
        ime.setCorrectionProfile(qwerty1D);
        ime.setFuzzyFlags(PinyinFuzzyFlag::None);
        c.clear();
        c.type("b");
        FCITX_ASSERT(c.candidatePinyins() ==
                     (CandPinyins{{1, syl(PinyinInitial::B)}}));

        // 10. Shuangpin single-key and non-graph corrections in
        // candidatePinyins() only (single-key corrections do not participate in
        // search).
        ime.setShuangpinProfile(std::make_shared<ShuangpinProfile>(
            ShuangpinBuiltinProfile::Ziranma));
        ime.setCorrectionProfile(qwerty1D);
        ime.setFuzzyFlags(PinyinFuzzyFlag::Correction);
        c.setUseShuangpin(true);

        // Single key "b" in Ziranma: Qwerty1D neighbors are 'v' (ZH) and 'n'
        // (N). Neither participates in search, both appear in
        // candidatePinyins() after exact 'b'.
        c.clear();
        c.type("b");
        FCITX_ASSERT(!c.candidateSet().contains("中"));
        FCITX_ASSERT(!c.candidateSet().contains("你"));
        FCITX_ASSERT(c.candidatePinyins() ==
                     (CandPinyins{{1, syl(PinyinInitial::B)},
                                  {1, syl(PinyinInitial::N)},
                                  {1, syl(PinyinInitial::ZH)}}));
        FCITX_ASSERT(c.pinPinyin(1, syl(PinyinInitial::ZH)));
        FCITX_ASSERT(c.candidateSet().contains("中"));

        // Single key "s" in Ziranma: Qwerty1D neighbors 'a' (Zero/A) and 'd'
        // (D/Invalid) both appear, with complete syllable {1, A} before bare
        // initial {1, D}.
        c.clear();
        c.type("s");
        FCITX_ASSERT(c.candidatePinyins() ==
                     (CandPinyins{{1, syl(PinyinInitial::S)},
                                  {1, syl(PinyinInitial::Zero, PinyinFinal::A)},
                                  {1, syl(PinyinInitial::D)}}));

        // Dynamic per-key weights in Shuangpin order single-key corrections by
        // weight and do not participate in search.
        ime.setCorrectionProfile(nullptr);
        c.clear();
        const std::array<PinyinKeyCandidate, 3> spWeightedXVN = {
            {{'x', 1.0F}, {'v', 0.6F}, {'n', 0.2F}}};
        FCITX_ASSERT(c.type('x', spWeightedXVN));
        FCITX_ASSERT(!c.candidateSet().contains("中"));
        FCITX_ASSERT(c.candidatePinyins() ==
                     (CandPinyins{{1, syl(PinyinInitial::X)},
                                  {1, syl(PinyinInitial::ZH)},
                                  {1, syl(PinyinInitial::N)}}));

        // Two-key Shuangpin input still exposes 1-key corrections after exact
        // pruned 1-key prefix.
        ime.setCorrectionProfile(qwerty1D);
        c.clear();
        c.type("ni");
        FCITX_ASSERT(c.candidatePinyins() ==
                     (CandPinyins{{2, syl(PinyinInitial::N, PinyinFinal::I)},
                                  {2, syl(PinyinInitial::B, PinyinFinal::I)},
                                  {2, syl(PinyinInitial::M, PinyinFinal::I)},
                                  {2, syl(PinyinInitial::N, PinyinFinal::U)},
                                  {2, syl(PinyinInitial::N, PinyinFinal::UO)},
                                  {1, syl(PinyinInitial::N)},
                                  {1, syl(PinyinInitial::B)},
                                  {1, syl(PinyinInitial::M)}}))
            << c.candidatePinyins();

        // Disabled Correction suppresses Shuangpin single-key corrections.
        ime.setFuzzyFlags(PinyinFuzzyFlag::None);
        c.clear();
        c.type("b");
        FCITX_ASSERT(c.candidatePinyins() ==
                     (CandPinyins{{1, syl(PinyinInitial::B)}}));

        // Rare syllable split ("wsi" -> "w" + "si") must not be suppressed
        // when Correction allows a typo-corrected 2-key match ("ws" -> "wa"),
        // while keeping the corrected 2-key reading available.
        ime.setFuzzyFlags(PinyinFuzzyFlag::Correction);
        ime.setCorrectionProfile(qwerty1D);
        c.clear();
        c.type("wsi");
        FCITX_ASSERT(c.candidatesToCursorSet().contains("无私"))
            << c.candidatesToCursorSet();
        {
            const auto candPinyins = c.candidatePinyins();
            FCITX_ASSERT(
                std::find(candPinyins.begin(), candPinyins.end(),
                          std::make_pair(size_t{2}, syl(PinyinInitial::W,
                                                        PinyinFinal::A))) !=
                candPinyins.end())
                << candPinyins;
        }
        c.clear();
        c.type("wsqu");
        FCITX_ASSERT(c.candidatesToCursorSet().contains("挖去"))
            << c.candidatesToCursorSet();

        // PinyinIME::partialSpMinLength controls PartialSp threshold.
        FCITX_ASSERT(ime.partialSpMinLength() == 4);
        ime.setCorrectionProfile(nullptr);
        ime.setFuzzyFlags(PinyinFuzzyFlag::PartialSp);
        c.clear();
        c.type("ni");
        FCITX_ASSERT(!c.candidatesToCursorSet().contains("拿出"))
            << c.candidatesToCursorSet();
        ime.setPartialSpMinLength(2);
        FCITX_ASSERT(ime.partialSpMinLength() == 2);
        c.clear();
        c.type("ni");
        FCITX_ASSERT(c.candidatesToCursorSet().contains("拿出"))
            << c.candidatesToCursorSet();
        ime.setPartialSpMinLength(4);

        c.clear();
        c.setUseShuangpin(false);
        ime.setShuangpinProfile(savedSp);
        ime.setCorrectionProfile(savedCorrection);
        ime.setFuzzyFlags(savedFlags);
    }

    // PinyinPreedit::userInputOffset() mapping coverage.
    {
        auto savedFlags = ime.fuzzyFlags();
        auto savedSp = ime.shuangpinProfile();
        ime.setFuzzyFlags(PinyinFuzzyFlag::None);
        c.setUseShuangpin(false);

        auto checkOffsetMap = [](const PinyinPreedit &info,
                                 const std::vector<size_t> &expected) {
            FCITX_ASSERT(info.text().size() + 1 == expected.size())
                << "text=\"" << info.text() << "\" size=" << info.text().size()
                << " expected=" << expected.size();
            for (size_t i = 0; i < expected.size(); ++i) {
                FCITX_ASSERT(info.userInputOffset(i) == expected[i])
                    << "text=\"" << info.text() << "\" offset=" << i
                    << " got=" << info.userInputOffset(i)
                    << " expected=" << expected[i];
            }
            // Out-of-bounds offsets clamp to the end of userInput().
            FCITX_ASSERT(info.userInputOffset(info.text().size() + 10) ==
                         expected.back());
        };

        // 1. Default-constructed and empty PinyinPreedit.
        {
            PinyinPreedit def;
            FCITX_ASSERT(def.userInputOffset(0) == 0);
            FCITX_ASSERT(def.userInputOffset(5) == 0);

            c.clear();
            auto emptyInfo = c.preeditInfo();
            checkOffsetMap(emptyInfo, {0});
            FCITX_ASSERT(emptyInfo.userInputOffset(emptyInfo.cursor()) ==
                         c.cursor());
        }

        // 2. Full Pinyin with multibyte "ü" and space between segments.
        {
            c.clear();
            c.type("nvedai");
            // "nüe dai": n(0) ü(1..3) e(3) ' '(4) d(5) a(6) i(7)
            auto pyInfo = c.preeditInfo(PinyinPreeditMode::Pinyin);
            FCITX_ASSERT(pyInfo.text() == "nüe dai");
            checkOffsetMap(pyInfo, {0, 1, 1, 2, 3, 3, 4, 5, 6});
            for (size_t pos = 0; pos <= c.size(); ++pos) {
                c.setCursor(pos);
                auto info = c.preeditInfo(PinyinPreeditMode::Pinyin);
                FCITX_ASSERT(info.userInputOffset(info.cursor()) == pos)
                    << "pos=" << pos << " cursor=" << info.cursor();
            }

            // RawText mode: "nve dai"
            auto rawInfo = c.preeditInfo(PinyinPreeditMode::RawText);
            FCITX_ASSERT(rawInfo.text() == "nve dai");
            checkOffsetMap(rawInfo, {0, 1, 2, 3, 3, 4, 5, 6});
        }

        // 3. Separators ("xi'an" -> "xi ' an").
        {
            c.clear();
            c.type("xi'an");
            auto info = c.preeditInfo(PinyinPreeditMode::RawText);
            FCITX_ASSERT(info.text() == "xi ' an");
            // x(0) i(1) ' '(2) '(3) ' '(4) a(5) n(6)
            checkOffsetMap(info, {0, 1, 2, 2, 3, 3, 4, 5});
            for (size_t pos = 0; pos <= c.size(); ++pos) {
                c.setCursor(pos);
                auto cur = c.preeditInfo(PinyinPreeditMode::RawText);
                FCITX_ASSERT(cur.userInputOffset(cur.cursor()) == pos);
            }
        }

        // 4. Pinned segments: clicking at/after pinnedRange keeps pins,
        // clicking inside/before cancels only pins past the mapped raw cursor.
        {
            const PinyinSyllable sylWo(PinyinInitial::W, PinyinFinal::O);
            const PinyinSyllable sylFan(PinyinInitial::F, PinyinFinal::AN);

            c.clear();
            c.type("wofangan");
            FCITX_ASSERT(c.pinPinyin(2, sylWo));
            FCITX_ASSERT(c.pinPinyin(3, sylFan));
            auto info = c.preeditInfo(PinyinPreeditMode::Pinyin);
            FCITX_ASSERT(info.text() == "wo fan gan");
            FCITX_ASSERT(info.pinnedRange() ==
                         (std::pair<size_t, size_t>{0, 6}));
            // w(0) o(1) ' '(2) f(3) a(4) n(5) ' '(6) g(7) a(8) n(9)
            checkOffsetMap(info, {0, 1, 2, 2, 3, 4, 5, 5, 6, 7, 8});

            // Clicking after pinned range ("wo fan g|an", byte 8) preserves
            // both pins.
            c.setCursor(info.userInputOffset(8));
            FCITX_ASSERT(c.cursor() == 6);
            FCITX_ASSERT(c.pinnedEnd() == 5);
            FCITX_ASSERT(c.candidateSet().contains("我反感"));

            // Clicking right at end of pinned range ("wo fan| gan", byte 6)
            // or after the space ("wo fan |gan", byte 7) preserves both pins.
            c.setCursor(info.userInputOffset(6));
            FCITX_ASSERT(c.cursor() == 5);
            FCITX_ASSERT(c.pinnedEnd() == 5);
            c.setCursor(info.userInputOffset(7));
            FCITX_ASSERT(c.cursor() == 5);
            FCITX_ASSERT(c.pinnedEnd() == 5);

            // Clicking inside second pin ("wo f|an gan", byte 4) cancels only
            // "fan" while keeping "wo".
            c.setCursor(info.userInputOffset(4));
            FCITX_ASSERT(c.cursor() == 3);
            FCITX_ASSERT(c.pinnedEnd() == 2);
            FCITX_ASSERT(c.candidateSet().contains("我方案"));

            // Shorter multibyte display ("lvva" + pin(3, lü) -> "lü a").
            c.clear();
            c.type("lvva");
            FCITX_ASSERT(c.pinPinyin(
                3, PinyinSyllable(PinyinInitial::L, PinyinFinal::V)));
            auto lvInfo = c.preeditInfo(PinyinPreeditMode::Pinyin);
            FCITX_ASSERT(lvInfo.text() == "lü a");
            // l(0) ü(1..3) ' '(3) a(4)
            checkOffsetMap(lvInfo, {0, 1, 1, 3, 3, 4});
            c.setCursor(lvInfo.userInputOffset(3));
            FCITX_ASSERT(c.cursor() == 3 && c.pinnedEnd() == 3);

            // Longer display ("sihao" + pin(2, shi) -> "shi hao").
            ime.setFuzzyFlags(PinyinFuzzyFlag::S_SH);
            c.clear();
            c.type("sihao");
            FCITX_ASSERT(c.pinPinyin(
                2, PinyinSyllable(PinyinInitial::SH, PinyinFinal::I)));
            auto shiInfo = c.preeditInfo(PinyinPreeditMode::Pinyin);
            FCITX_ASSERT(shiInfo.text() == "shi hao");
            // s(0) h(1) i(2) ' '(3) h(4) a(5) o(6)
            checkOffsetMap(shiInfo, {0, 1, 1, 2, 2, 3, 4, 5});
            c.setCursor(shiInfo.userInputOffset(3));
            FCITX_ASSERT(c.cursor() == 2 && c.pinnedEnd() == 2);
            ime.setFuzzyFlags(PinyinFuzzyFlag::None);
        }

        // 5. Selected hanzi + pin, multi-selection, trailing separator, and
        // custom selections.
        {
            const PinyinSyllable sylFan(PinyinInitial::F, PinyinFinal::AN);
            c.clear();
            c.type("wofangan");
            size_t woIdx = 0;
            for (; woIdx < c.candidates().size(); ++woIdx) {
                if (c.candidates()[woIdx].toString() == "我") {
                    break;
                }
            }
            FCITX_ASSERT(woIdx < c.candidates().size());
            c.select(woIdx);
            FCITX_ASSERT(c.pinPinyin(3, sylFan));
            auto info = c.preeditInfo(PinyinPreeditMode::Pinyin);
            FCITX_ASSERT(info.text() == "我fan gan");
            // "我"(0..3) f(3) a(4) n(5) ' '(6) g(7) a(8) n(9)
            checkOffsetMap(info, {0, 0, 0, 2, 3, 4, 5, 5, 6, 7, 8});

            // Copy/move semantics preserve segment metadata.
            PinyinPreedit copied(info);
            PinyinPreedit moved(std::move(copied));
            checkOffsetMap(moved, {0, 0, 0, 2, 3, 4, 5, 5, 6, 7, 8});

            // Clicking at "我fan| gan" (byte 6) keeps both selection and pin.
            c.setCursor(info.userInputOffset(6));
            FCITX_ASSERT(c.selectedLength() == 2 && c.pinnedEnd() == 5 &&
                         c.cursor() == 5);
            // Clicking at "我|fan gan" (byte 3) keeps selection and cancels
            // pin.
            c.setCursor(info.userInputOffset(3));
            FCITX_ASSERT(c.selectedLength() == 2 && c.pinnedEnd() == 2 &&
                         c.cursor() == 2);
            // Clicking at "|我fan gan" (byte 0) cancels selection too.
            c.setCursor(info.userInputOffset(0));
            FCITX_ASSERT(c.selectedLength() == 0 && c.cursor() == 0);

            // Selection with trailing separator ("ni'" -> select "你").
            c.clear();
            c.type("ni'");
            size_t niIdx = 0;
            for (; niIdx < c.candidates().size(); ++niIdx) {
                if (c.candidates()[niIdx].toString() == "你") {
                    break;
                }
            }
            FCITX_ASSERT(niIdx < c.candidates().size());
            c.select(niIdx);
            FCITX_ASSERT(c.selected());
            auto niInfo = c.preeditInfo(PinyinPreeditMode::Pinyin);
            FCITX_ASSERT(niInfo.text() == "你");
            checkOffsetMap(niInfo, {0, 0, 0, 3});

            // Empty custom selection (partial and fully selected) and custom
            // selection containing spaces.
            c.clear();
            c.type("erhao");
            c.selectCustom(2, "");
            auto emptySelInfo = c.preeditInfo(PinyinPreeditMode::Pinyin);
            FCITX_ASSERT(emptySelInfo.text() == "hao");
            checkOffsetMap(emptySelInfo, {2, 3, 4, 5});

            c.clear();
            c.type("er");
            c.selectCustom(2, "");
            auto fullEmptySelInfo = c.preeditInfo(PinyinPreeditMode::Pinyin);
            FCITX_ASSERT(fullEmptySelInfo.text().empty());
            checkOffsetMap(fullEmptySelInfo, {2});

            c.clear();
            c.type("hellonihao");
            c.selectCustom(5, "a b");
            auto spaceSelInfo = c.preeditInfo(PinyinPreeditMode::Pinyin);
            FCITX_ASSERT(spaceSelInfo.text() == "a bni hao");
            // 'a'(0) ' '(1) 'b'(2) n(3) i(4) ' '(5) h(6) a(7) o(8)
            checkOffsetMap(spaceSelInfo, {0, 0, 0, 5, 6, 7, 7, 8, 9, 10});
        }

        // 6. Shuangpin (consonant initial, zero initial with/without '_', and
        // 1-byte pinned expansion).
        {
            ime.setShuangpinProfile(std::make_shared<ShuangpinProfile>(
                ShuangpinBuiltinProfile::Ziranma));
            c.setUseShuangpin(true);

            // "vh" -> "zhang" (ZH + ANG)
            c.clear();
            c.type("vh");
            auto vhInfo = c.preeditInfo(PinyinPreeditMode::Pinyin);
            FCITX_ASSERT(vhInfo.text() == "zhang");
            // z(0) h(1) a(2) n(3) g(4)
            checkOffsetMap(vhInfo, {0, 0, 1, 1, 1, 2});
            for (size_t pos = 0; pos <= c.size(); ++pos) {
                c.setCursor(pos);
                auto cur = c.preeditInfo(PinyinPreeditMode::Pinyin);
                FCITX_ASSERT(cur.userInputOffset(cur.cursor()) == pos);
            }

            // "nv" -> "nü" (multibyte final in Shuangpin)
            c.clear();
            c.type("nv");
            auto nvInfo = c.preeditInfo(PinyinPreeditMode::Pinyin);
            FCITX_ASSERT(nvInfo.text() == "nü");
            checkOffsetMap(nvInfo, {0, 1, 1, 2});
            for (size_t pos = 0; pos <= c.size(); ++pos) {
                c.setCursor(pos);
                auto cur = c.preeditInfo(PinyinPreeditMode::Pinyin);
                FCITX_ASSERT(cur.userInputOffset(cur.cursor()) == pos);
            }

            // Zero initial "oj" -> "an" (cursor at end) and "_an" (cursor at 1)
            c.clear();
            c.type("oj");
            auto ojEnd = c.preeditInfo(PinyinPreeditMode::Pinyin);
            FCITX_ASSERT(ojEnd.text() == "an");
            checkOffsetMap(ojEnd, {0, 1, 2});
            c.setCursor(1);
            auto ojMid = c.preeditInfo(PinyinPreeditMode::Pinyin);
            FCITX_ASSERT(ojMid.text() == "_an" && ojMid.cursor() == 1);
            checkOffsetMap(ojMid, {0, 1, 1, 2});
            FCITX_ASSERT(ojMid.userInputOffset(ojMid.cursor()) == 1);

            // Single-char zero initial "oo" -> "o" (cursor at end) and "_o"
            // (cursor at 1)
            c.clear();
            c.type("oo");
            auto ooEnd = c.preeditInfo(PinyinPreeditMode::Pinyin);
            FCITX_ASSERT(ooEnd.text() == "o");
            checkOffsetMap(ooEnd, {0, 2});
            c.setCursor(1);
            auto ooMid = c.preeditInfo(PinyinPreeditMode::Pinyin);
            FCITX_ASSERT(ooMid.text() == "_o" && ooMid.cursor() == 1);
            checkOffsetMap(ooMid, {0, 1, 2});
            FCITX_ASSERT(ooMid.userInputOffset(ooMid.cursor()) == 1);

            // 1-byte Shuangpin pin expanding to multi-byte syllable ("va" +
            // pin(1, zha) -> "zha a").
            c.clear();
            c.type("va");
            FCITX_ASSERT(c.pinPinyin(
                1, PinyinSyllable(PinyinInitial::ZH, PinyinFinal::A)));
            auto spPinInfo = c.preeditInfo(PinyinPreeditMode::Pinyin);
            FCITX_ASSERT(spPinInfo.text() == "zha a");
            // z(0) h(1) a(2) ' '(3) a(4)
            checkOffsetMap(spPinInfo, {0, 0, 0, 1, 1, 2});
            c.setCursor(spPinInfo.userInputOffset(3));
            FCITX_ASSERT(c.cursor() == 1 && c.pinnedEnd() == 1);
        }

        c.clear();
        c.setUseShuangpin(false);
        ime.setShuangpinProfile(savedSp);
        ime.setFuzzyFlags(savedFlags);
    }

    return 0;
}
