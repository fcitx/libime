/*
 * SPDX-FileCopyrightText: 2026-2026 CSSlayer <wengxt@gmail.com>
 *
 * SPDX-License-Identifier: LGPL-2.1-or-later
 */
#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <numbers>
#include <span>
#include <unordered_map>
#include <vector>
#include <fcitx-utils/log.h>
#include "libime/pinyin/pinyincorrectionprofile.h"
#include "libime/pinyin/pinyinencoder.h"

using namespace libime;

namespace {

float weightOf(std::span<const PinyinKeyCandidate> list, char key) {
    auto iter = std::ranges::find(list, key, &PinyinKeyCandidate::key);
    return iter == list.end() ? -1.0F : iter->weight;
}

void testBuiltinQwerty() {
    PinyinCorrectionProfile profile(BuiltinPinyinCorrectionProfile::Qwerty);

    // Horizontal neighbors only.
    const auto &fCands = profile.candidates('f');
    FCITX_ASSERT(fCands.size() == 3);
    FCITX_ASSERT(fCands[0].key == 'f' && fCands[0].weight == 1.0F);
    const float wD = weightOf(fCands, 'd');
    const float wG = weightOf(fCands, 'g');
    FCITX_ASSERT(wD > 0.0F && wD < 1.0F);
    FCITX_ASSERT(std::abs(wD - wG) < 1e-7F);
    FCITX_ASSERT(weightOf(fCands, 'r') < 0.0F);
    FCITX_ASSERT(weightOf(fCands, 'v') < 0.0F);

    // Default neighbor weight matches 10 * log10(0.5).
    FCITX_ASSERT(std::abs(std::log10(wD) - 10.0F * std::log10(0.5F)) < 1e-5F);

    // Uppercase lookup is normalized to lowercase; unknown key returns empty.
    FCITX_ASSERT(std::ranges::equal(profile.candidates('F'), fCands));
    FCITX_ASSERT(profile.candidates('1').empty());

    // Legacy correctionMap and deprecated pinyinMap stay intact.
    FCITX_ASSERT(profile.correctionMap().contains('w'));
    auto [begin, end] = profile.pinyinMap().equal_range("zhyi");
    FCITX_ASSERT(begin != end);
    bool foundZhui = false;
    for (auto iter = begin; iter != end; ++iter) {
        if (iter->initial() == PinyinInitial::ZH &&
            iter->final() == PinyinFinal::UI &&
            iter->flags().test(PinyinFuzzyFlag::Correction)) {
            foundZhui = true;
            break;
        }
    }
    FCITX_ASSERT(foundZhui);

    // No 2D layout geometry -> candidatesAt returns empty.
    FCITX_ASSERT(profile.candidatesAt(0.0F, 0.0F).empty());
}

void testLegacyAsymmetricMapping() {
    // True 'u' may be mistyped as 'y', but NOT vice versa.
    // Braced initialization must remain unambiguous against the tagged
    // weighted-mapping constructor.
    PinyinCorrectionProfile profile({{'u', {'y'}}});
    PinyinCorrectionProfile multiNeighbor({{'u', {'y', 'i'}}, {'i', {'o'}}});
    FCITX_ASSERT(multiNeighbor.candidates('y').size() == 2);

    // Typing 'y' can be intended as 'y' or 'u'.
    const auto &yCands = profile.candidates('y');
    FCITX_ASSERT(yCands.size() == 2);
    FCITX_ASSERT(yCands[0].key == 'y' && yCands[0].weight == 1.0F);
    FCITX_ASSERT(yCands[1].key == 'u' && yCands[1].weight > 0.0F &&
                 yCands[1].weight < 1.0F);

    // Typing 'u' should NOT map to 'y'.
    const auto &uCands = profile.candidates('u');
    FCITX_ASSERT(uCands.size() == 1);
    FCITX_ASSERT(uCands[0].key == 'u' && uCands[0].weight == 1.0F);
}

void testDefaultConstants() {
    // defaultSigma = 1 / sqrt(20 * ln 2), so exp(-0.5 / sigma^2) == 2^-10.
    const float expectedSigma =
        static_cast<float>(1.0 / std::sqrt(20.0 * std::numbers::ln2_v<double>));
    FCITX_ASSERT(std::abs(PinyinCorrectionProfile::defaultSigma -
                          expectedSigma) < 1e-6F);
    const float unitWeight =
        std::exp(-0.5F / (PinyinCorrectionProfile::defaultSigma *
                          PinyinCorrectionProfile::defaultSigma));
    FCITX_ASSERT(std::abs(std::log10(unitWeight) - 10.0F * std::log10(0.5F)) <
                 1e-4F);
}

void testBuiltinQwerty2D() {
    PinyinCorrectionProfile profile(BuiltinPinyinCorrectionProfile::Qwerty2D);

    const auto &fCands = profile.candidates('f');
    FCITX_ASSERT(!fCands.empty() && fCands[0].key == 'f');
    // Unit-distance horizontal neighbor in Qwerty2D matches legacy 10 *
    // log10(0.5) penalty.
    const float wD = weightOf(fCands, 'd');
    FCITX_ASSERT(std::abs(std::log10(wD) - 10.0F * std::log10(0.5F)) < 1e-4F);
    // Horizontal (d/g, dist 1.0) > vertical (r, dist 1.03) > diagonal (v/c,
    // dist 1.12) > farther diagonal (t, dist 1.25).
    FCITX_ASSERT(wD > weightOf(fCands, 'r'));
    FCITX_ASSERT(weightOf(fCands, 'r') > weightOf(fCands, 'v'));
    FCITX_ASSERT(weightOf(fCands, 'v') > weightOf(fCands, 't'));
    FCITX_ASSERT(weightOf(fCands, 't') > 0.0F);

    // Non-adjacent key ('e' at d=1.60) is excluded by defaultMaxDistance (1.4).
    FCITX_ASSERT(weightOf(fCands, 'e') < 0.0F);

    // Vertical adjacency ('k' below 'i', 'l' below 'o').
    FCITX_ASSERT(weightOf(profile.candidates('k'), 'i') > 0.0F);
    FCITX_ASSERT(weightOf(profile.candidates('l'), 'o') > 0.0F);
    FCITX_ASSERT(profile.correctionMap().contains('o'));
    FCITX_ASSERT(std::ranges::find(profile.correctionMap().at('o'), 'l') !=
                 profile.correctionMap().at('o').end());

    // Touch coordinates: center of 's' (1.25, 1.0).
    auto centerS = profile.candidatesAt(1.25F, 1.0F);
    FCITX_ASSERT(!centerS.empty() && centerS[0].key == 's');
    FCITX_ASSERT(std::abs(centerS[0].weight - 1.0F) < 1e-5F);
    FCITX_ASSERT(weightOf(centerS, 'a') > 0.0F &&
                 weightOf(centerS, 'a') < 0.01F);

    // Touch coordinates: borderline between 'a' (0.25, 1.0) and 's' (1.25, 1).
    auto borderAS = profile.candidatesAt(0.80F, 1.0F);
    FCITX_ASSERT(borderAS.size() >= 2);
    FCITX_ASSERT(borderAS[0].key == 's');
    FCITX_ASSERT(borderAS[1].key == 'a');
    FCITX_ASSERT(borderAS[1].weight / borderAS[0].weight > 0.4F);

    // Respects stored maxDistance on default candidatesAt(x, y), and explicit
    // override on candidatesAt(x, y, maxDistance, maxCandidates).
    FCITX_ASSERT(profile.candidatesAt(100.0F, 100.0F).empty());
    auto limited = profile.candidatesAt(
        3.25F, 1.0F, PinyinCorrectionProfile::defaultMaxDistance, 2);
    FCITX_ASSERT(limited.size() == 2);
}

void testCustomLayoutAndWeightedMapping() {
    // Custom keyWidth/keyHeight + stored maxDistance/maxNeighbors are reused by
    // candidatesAt(x, y), and tuning sigma does not alter the normalized cutoff
    // radius.
    const std::array<PinyinKeyPosition, 4> layout = {{
        {'a', 0.0F, 0.0F},
        {'b', 1.0F, 0.0F},
        {'c', 0.0F, 1.0F},
        {'d', 1.5F, 0.0F},
    }};
    PinyinCorrectionProfile layoutProfile(layout, /*keyWidth=*/1.0F,
                                          /*keyHeight=*/1.0F,
                                          /*sigma=*/0.5F,
                                          /*maxDistance=*/1.2F,
                                          /*maxNeighbors=*/2);
    const auto &aCands = layoutProfile.candidates('a');
    FCITX_ASSERT(aCands.size() == 3);
    FCITX_ASSERT(aCands[0].key == 'a');
    // 'd' at distance 1.5 is outside maxDistance=1.2 despite larger sigma=0.5.
    FCITX_ASSERT(weightOf(aCands, 'd') < 0.0F);
    // Stored maxDistance and maxNeighbors are respected by candidatesAt(x, y).
    auto atA = layoutProfile.candidatesAt(0.0F, 0.0F);
    FCITX_ASSERT(atA.size() == 3);
    FCITX_ASSERT(weightOf(atA, 'd') < 0.0F);
    // Explicit override can widen the cutoff.
    auto atAWide = layoutProfile.candidatesAt(0.0F, 0.0F, 2.0F, 4);
    FCITX_ASSERT(atAWide.size() == 4);
    FCITX_ASSERT(weightOf(atAWide, 'd') > 0.0F);

    // Rectangular soft-keyboard layout in pixel/dp units (40x60 keys): passing
    // keyWidth=40, keyHeight=60 normalizes both axes without manually scaling
    // sigma, giving equal weights to horizontal (dx=40) and vertical (dy=60)
    // neighbors and keeping defaultMaxDistance (1.4 key-pitches).
    const float keyW = 40.0F;
    const float keyH = 60.0F;
    const std::array<PinyinKeyPosition, 4> rectLayout = {{
        {'a', 0.0F, 0.0F},
        {'b', keyW, 0.0F},
        {'c', 0.0F, keyH},
        {'d', 2.0F * keyW, 0.0F},
    }};
    PinyinCorrectionProfile rectProfile(rectLayout, keyW, keyH);
    const auto &rectCands = rectProfile.candidates('a');
    FCITX_ASSERT(rectCands.size() == 3);
    const float wRectB = weightOf(rectCands, 'b');
    const float wRectC = weightOf(rectCands, 'c');
    FCITX_ASSERT(wRectB > 0.0F && std::abs(wRectB - wRectC) < 1e-6F);
    FCITX_ASSERT(std::abs(std::log10(wRectB) - 10.0F * std::log10(0.5F)) <
                 1e-4F);
    FCITX_ASSERT(weightOf(rectCands, 'd') < 0.0F);
    auto rectAtA = rectProfile.candidatesAt(0.0F, 0.0F);
    FCITX_ASSERT(rectAtA.size() == 3);
    FCITX_ASSERT(weightOf(rectAtA, 'd') < 0.0F);

    // Weighted mapping deduplication, case-merging, sanitization, and sorting.
    const float nan = std::numeric_limits<float>::quiet_NaN();
    PinyinCorrectionProfile weightedProfile(
        PinyinCorrectionProfile::weightedMapping,
        {
            {'Y',
             {
                 {'u', 0.2F},
                 {'U', 0.5F}, // duplicate keeping max weight
                 {'y', 1.0F},
                 {'t', 0.0F},  // invalid: zero
                 {'i', -0.1F}, // invalid: negative
                 {'h', nan},   // invalid: NaN
             }},
            {'y',
             {
                 {'g', 0.4F}, // merged into normalized key 'y'
             }},
        });
    const auto &yCands = weightedProfile.candidates('y');
    FCITX_ASSERT(yCands.size() == 3);
    FCITX_ASSERT(yCands[0].key == 'y' && yCands[0].weight == 1.0F);
    FCITX_ASSERT(yCands[1].key == 'u' && yCands[1].weight == 0.5F);
    FCITX_ASSERT(yCands[2].key == 'g' && yCands[2].weight == 0.4F);
    FCITX_ASSERT(weightedProfile.correctionMap().contains('u'));
    const auto &uMistyped = weightedProfile.correctionMap().at('u');
    FCITX_ASSERT(std::ranges::find(uMistyped, 'y') != uMistyped.end());
    FCITX_ASSERT(weightedProfile.correctionMap().contains('g'));

    // Tiny positive sigma must not overflow into NaN at the key center.
    const std::array<PinyinKeyPosition, 2> tinySigmaLayout = {{
        {'a', 0.0F, 0.0F},
        {'b', 1.0F, 0.0F},
    }};
    PinyinCorrectionProfile tinySigmaProfile(tinySigmaLayout, 1.0F, 1.0F,
                                             1e-20F);
    const auto &tinyAtA = tinySigmaProfile.candidates('a');
    FCITX_ASSERT(tinyAtA.size() == 1);
    FCITX_ASSERT(tinyAtA[0].key == 'a' && tinyAtA[0].weight == 1.0F);
    auto tinyCoord = tinySigmaProfile.candidatesAt(0.0F, 0.0F);
    FCITX_ASSERT(tinyCoord.size() == 1);
    FCITX_ASSERT(tinyCoord[0].key == 'a' && tinyCoord[0].weight == 1.0F);

    // Coincident keys must still respect maxNeighbors + 1 when inserting self.
    const std::array<PinyinKeyPosition, 3> coincidentLayout = {{
        {'a', 0.0F, 0.0F},
        {'b', 0.0F, 0.0F},
        {'c', 0.0F, 0.0F},
    }};
    PinyinCorrectionProfile limitedCoincident(
        coincidentLayout, 1.0F, 1.0F, PinyinCorrectionProfile::defaultSigma,
        PinyinCorrectionProfile::defaultMaxDistance, /*maxNeighbors=*/1);
    const auto &cCands = limitedCoincident.candidates('c');
    FCITX_ASSERT(cCands.size() == 2);
    FCITX_ASSERT(weightOf(cCands, 'c') == 1.0F);

    PinyinCorrectionProfile unlimitedCoincident(
        coincidentLayout, 1.0F, 1.0F, PinyinCorrectionProfile::defaultSigma,
        PinyinCorrectionProfile::defaultMaxDistance, /*maxNeighbors=*/0);
    FCITX_ASSERT(unlimitedCoincident.candidates('c').size() == 3);

    // Duplicate key positions merged under maxNeighbors must still retain self.
    const std::array<PinyinKeyPosition, 4> duplicateKeyLayout = {{
        {'c', 0.0F, 0.0F},
        {'a', 0.0F, 0.0F},
        {'b', 10.0F, 0.0F},
        {'c', 10.0F, 0.0F},
    }};
    PinyinCorrectionProfile mergedDupProfile(
        duplicateKeyLayout, 1.0F, 1.0F, PinyinCorrectionProfile::defaultSigma,
        PinyinCorrectionProfile::defaultMaxDistance, /*maxNeighbors=*/1);
    const auto &mergedCCands = mergedDupProfile.candidates('c');
    FCITX_ASSERT(mergedCCands.size() == 2);
    FCITX_ASSERT(weightOf(mergedCCands, 'c') == 1.0F);

    // Non-finite touch coordinates or layout coordinates must be rejected.
    FCITX_ASSERT(layoutProfile.candidatesAt(nan, 0.0F).empty());
    FCITX_ASSERT(layoutProfile.candidatesAt(0.0F, nan).empty());
    const std::array<PinyinKeyPosition, 2> nanLayout = {{
        {'a', 0.0F, 0.0F},
        {'b', nan, 0.0F},
    }};
    PinyinCorrectionProfile nanLayoutProfile(nanLayout);
    FCITX_ASSERT(nanLayoutProfile.candidates('b').empty());
    auto atValidA = nanLayoutProfile.candidatesAt(0.0F, 0.0F);
    FCITX_ASSERT(atValidA.size() == 1 && atValidA[0].key == 'a');
}

} // namespace

int main() {
    testDefaultConstants();
    testBuiltinQwerty();
    testLegacyAsymmetricMapping();
    testBuiltinQwerty2D();
    testCustomLayoutAndWeightedMapping();
    return 0;
}
