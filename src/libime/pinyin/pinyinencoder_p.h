/*
 * SPDX-FileCopyrightText: 2026-2026 CSSlayer <wengxt@gmail.com>
 *
 * SPDX-License-Identifier: LGPL-2.1-or-later
 */
#ifndef _FCITX_LIBIME_PINYIN_PINYINENCODER_P_H_
#define _FCITX_LIBIME_PINYIN_PINYINENCODER_P_H_

#include <cstddef>
#include <span>
#include <string>
#include <string_view>
#include <vector>
#include <boost/container/small_vector.hpp>
#include <fcitx-utils/charutils.h>
#include "libime/core/segmentgraph.h"
#include "pinyincorrectionprofile.h"
#include "pinyinencoder.h"
#include "shuangpinprofile.h"

namespace libime {

struct NormalizedKeyCandidate {
    char key = '\0';
    float cost = 0.0F; // <= 0.0F (log10 penalty; 0.0F = non-correction)
};

class NormalizedKeyInput {
public:
    using CandidateKeys =
        boost::container::small_vector<NormalizedKeyCandidate, 8>;

    NormalizedKeyInput() = default;
    NormalizedKeyInput(char primary, std::span<const PinyinKeyCandidate> raw,
                       float penaltyScale = 1.0F);

    char primary() const { return primary_; }
    const CandidateKeys &candidates() const { return candidates_; }

    char topCandidateKey() const {
        return candidates_.empty() ? primary_ : candidates_[0].key;
    }

    bool isLiteralUpper() const {
        return candidates_.size() == 1 &&
               fcitx::charutils::isupper(candidates_[0].key);
    }

    // True when multiple candidates share the top zero-cost weight (e.g., an
    // equidistant touch point or a multi-letter keypad), so greedy
    // longest-match segmentation cannot cover all tied interpretations.
    bool hasTiedPrimaryCandidates() const {
        return candidates_.size() >= 2 && candidates_[1].cost == 0.0F;
    }

    // True when this key carries any penalized correction candidates.
    bool hasCorrectionCandidates() const {
        return !candidates_.empty() && candidates_.back().cost < 0.0F;
    }

private:
    char primary_ = '\0';
    // Sorted by descending cost (<= 0.0F), with candidates_[0].cost == 0.0F
    // whenever non-empty.
    CandidateKeys candidates_;
};

struct WeightedPinyinFuzzy {
    PinyinFuzzyFlags flags = PinyinFuzzyFlag::None;
    float correctionCost = 0.0F; // <= 0.0F
    bool isCorrection = false;
};

using MatchedWeightedPinyinSyllables =
    FuzzyPinyinSyllables<WeightedPinyinFuzzy>;

NormalizedKeyInput
buildNormalizedKeyInput(char primary, const PinyinCorrectionProfile *profile,
                        float penaltyScale = 1.0F);

std::vector<NormalizedKeyInput>
buildNormalizedKeyInputs(std::string_view text,
                         const PinyinCorrectionProfile *profile,
                         float penaltyScale = 1.0F);

SegmentGraph parseUserPinyinWeighted(std::string userPinyin,
                                     std::span<const NormalizedKeyInput> keys,
                                     PinyinFuzzyFlags flags,
                                     bool forceFullSegmentation = false);

MatchedWeightedPinyinSyllables
stringToWeightedSyllables(std::span<const NormalizedKeyInput> keys,
                          PinyinFuzzyFlags flags,
                          bool allowBareInitialCorrection = false);

SegmentGraph
parseUserShuangpinWeighted(std::string userPinyin,
                           std::span<const NormalizedKeyInput> keys,
                           const ShuangpinProfile &sp, PinyinFuzzyFlags flags,
                           size_t partialSpMinLength = 4);

MatchedWeightedPinyinSyllables
shuangpinToWeightedSyllables(std::span<const NormalizedKeyInput> keys,
                             const ShuangpinProfile &sp, PinyinFuzzyFlags flags,
                             bool allowSingleKeyCorrection = false);

} // namespace libime

#endif // _FCITX_LIBIME_PINYIN_PINYINENCODER_P_H_
