/*
 * SPDX-FileCopyrightText: 2024-2024 CSSlayer <wengxt@gmail.com>
 *
 * SPDX-License-Identifier: LGPL-2.1-or-later
 */
#include "pinyincorrectionprofile.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <memory>
#include <span>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>
#include <fcitx-utils/charutils.h>
#include <fcitx-utils/macros.h>
#include "constants.h"
#include "pinyindata.h"
#include "pinyinencoder.h"

namespace libime {

namespace {

static_assert(PINYIN_CORRECTION_FUZZY_FACTOR == 10,
              "PinyinCorrectionProfile::defaultSigma assumes factor == 10");

constexpr float defaultCorrectionWeight() {
    // Matches 10 * log10(0.5) when converted via log10(weight).
    float w = 1.0F;
    for (int i = 0; i < PINYIN_CORRECTION_FUZZY_FACTOR; ++i) {
        w *= 0.5F;
    }
    return w;
}

/*
 * Helper function to create mapping based on keyboard rows.
 * Function assume that the key can only be corrected to the key adjcent to it.
 */
std::unordered_map<char, std::vector<char>>
mappingFromRows(const std::vector<std::string> &rows) {
    std::unordered_map<char, std::vector<char>> result;
    for (const auto &row : rows) {
        for (size_t i = 0; i < row.size(); i++) {
            std::vector<char> items;
            if (i > 0) {
                items.push_back(row[i - 1]);
            }
            if (i + 1 < row.size()) {
                items.push_back(row[i + 1]);
            }
            result[row[i]] = std::move(items);
        }
    }
    return result;
}

std::vector<PinyinKeyPosition> qwerty2DLayout() {
    std::vector<PinyinKeyPosition> result;
    result.reserve(26);
    constexpr std::array<std::pair<const char *, float>, 3> rows = {{
        {"qwertyuiop", 0.0F},
        {"asdfghjkl", 0.25F},
        {"zxcvbnm", 0.75F},
    }};
    for (size_t r = 0; r < rows.size(); ++r) {
        const std::string_view keys = rows[r].first;
        const float xOffset = rows[r].second;
        for (size_t c = 0; c < keys.size(); ++c) {
            result.push_back(PinyinKeyPosition{
                .key = keys[c],
                .x = xOffset + static_cast<float>(c),
                .y = static_cast<float>(r),
            });
        }
    }
    return result;
}

std::vector<PinyinKeyCandidate>
sanitizeCandidates(const std::vector<PinyinKeyCandidate> &input) {
    std::vector<PinyinKeyCandidate> result;
    result.reserve(input.size());
    for (const auto &cand : input) {
        if (cand.key == '\0' || !(cand.weight > 0.0F) ||
            !std::isfinite(cand.weight)) {
            continue;
        }
        const char key = fcitx::charutils::tolower(cand.key);
        auto iter = std::ranges::find_if(
            result, [key](const auto &item) { return item.key == key; });
        if (iter == result.end()) {
            result.push_back(PinyinKeyCandidate{key, cand.weight});
        } else if (cand.weight > iter->weight) {
            iter->weight = cand.weight;
        }
    }
    std::ranges::sort(result, [](const auto &lhs, const auto &rhs) {
        if (lhs.weight != rhs.weight) {
            return lhs.weight > rhs.weight;
        }
        return lhs.key < rhs.key;
    });
    return result;
}

void buildPinyinMapFromCorrectionMap(
    PinyinMap &pinyinMap,
    const std::unordered_map<char, std::vector<char>> &mapping) {
    pinyinMap = getPinyinMapV2();
    if (mapping.empty()) {
        return;
    }
    std::vector<PinyinEntry> newEntries;
    for (const auto &item : pinyinMap) {
        for (size_t i = 0; i < item.pinyin().size(); i++) {
            auto chr = item.pinyin()[i];
            auto swap = mapping.find(chr);
            if (swap == mapping.end() || swap->second.empty()) {
                continue;
            }
            auto newEntry = item.pinyin();
            for (auto sub : swap->second) {
                newEntry[i] = sub;
                newEntries.push_back(
                    PinyinEntry(newEntry.data(), item.initial(), item.final(),
                                item.flags() | PinyinFuzzyFlag::Correction));
                newEntry[i] = chr;
            }
        }
    }
    for (const auto &newEntry : newEntries) {
        pinyinMap.insert(newEntry);
    }
}

std::vector<PinyinKeyCandidate>
computeCandidatesAt(std::span<const PinyinKeyPosition> layout, float keyWidth,
                    float keyHeight, float sigma, float x, float y,
                    float maxDistance, size_t maxCandidates) {
    if (layout.empty() || !(keyWidth > 0.0F) || !(keyHeight > 0.0F) ||
        !(sigma > 0.0F) || !std::isfinite(x) || !std::isfinite(y)) {
        return {};
    }
    struct ScoredKey {
        char key;
        float weight;
        float distSq;
    };
    std::vector<ScoredKey> scored;
    scored.reserve(layout.size());
    const float maxDistSq = maxDistance > 0.0F && std::isfinite(maxDistance)
                                ? maxDistance * maxDistance
                                : -1.0F;
    for (const auto &pos : layout) {
        if (pos.key == '\0') {
            continue;
        }
        const float ux = (pos.x - x) / keyWidth;
        const float uy = (pos.y - y) / keyHeight;
        const float distSq = ux * ux + uy * uy;
        if (!std::isfinite(distSq) ||
            (maxDistSq >= 0.0F && distSq > maxDistSq + 1e-5F)) {
            continue;
        }
        float weight = 1.0F;
        if (distSq > 0.0F) {
            const double dxSigma =
                static_cast<double>(ux) / static_cast<double>(sigma);
            const double dySigma =
                static_cast<double>(uy) / static_cast<double>(sigma);
            weight = static_cast<float>(
                std::exp(-0.5 * (dxSigma * dxSigma + dySigma * dySigma)));
        }
        if (!(weight > 0.0F) || !std::isfinite(weight)) {
            continue;
        }
        const char key = fcitx::charutils::tolower(pos.key);
        auto iter = std::ranges::find_if(
            scored, [key](const auto &item) { return item.key == key; });
        if (iter == scored.end()) {
            scored.push_back({key, weight, distSq});
        } else if (weight > iter->weight) {
            iter->weight = weight;
            iter->distSq = distSq;
        }
    }
    std::ranges::sort(scored, [](const auto &lhs, const auto &rhs) {
        if (lhs.weight != rhs.weight) {
            return lhs.weight > rhs.weight;
        }
        if (lhs.distSq != rhs.distSq) {
            return lhs.distSq < rhs.distSq;
        }
        return lhs.key < rhs.key;
    });
    if (maxCandidates > 0 && scored.size() > maxCandidates) {
        scored.resize(maxCandidates);
    }
    std::vector<PinyinKeyCandidate> result;
    result.reserve(scored.size());
    for (const auto &item : scored) {
        result.push_back(PinyinKeyCandidate{item.key, item.weight});
    }
    return result;
}

} // namespace

class PinyinCorrectionProfilePrivate {
public:
    mutable PinyinMap pinyinMap_;
    mutable bool pinyinMapBuilt_ = false;
    std::unordered_map<char, std::vector<char>> correctionMap_;
    std::unordered_map<char, std::vector<PinyinKeyCandidate>> candidateMap_;
    std::vector<PinyinKeyPosition> layout_;
    float keyWidth_ = 1.0F;
    float keyHeight_ = 1.0F;
    float sigma_ = PinyinCorrectionProfile::defaultSigma;
    float maxDistance_ = PinyinCorrectionProfile::defaultMaxDistance;
    size_t maxNeighbors_ = 6;

    void initFromLegacyMapping(
        const std::unordered_map<char, std::vector<char>> &mapping) {
        correctionMap_ = mapping;
        pinyinMap_.clear();
        pinyinMapBuilt_ = false;

        // Invert correctionMap_ (intended -> mistyped[]) into candidateMap_
        // (typed -> [(intended, weight)]).
        candidateMap_.clear();
        const float neighborWeight = defaultCorrectionWeight();
        for (const auto &[intended, mistypedList] : mapping) {
            const char intendedLower = fcitx::charutils::tolower(intended);
            auto &selfList = candidateMap_[intendedLower];
            if (selfList.empty()) {
                selfList.push_back(PinyinKeyCandidate{intendedLower, 1.0F});
            }
            for (char mistyped : mistypedList) {
                const char mistypedLower = fcitx::charutils::tolower(mistyped);
                auto &list = candidateMap_[mistypedLower];
                if (list.empty()) {
                    list.push_back(PinyinKeyCandidate{mistypedLower, 1.0F});
                }
                if (mistypedLower != intendedLower) {
                    list.push_back(
                        PinyinKeyCandidate{intendedLower, neighborWeight});
                }
            }
        }
        for (auto &[key, list] : candidateMap_) {
            list = sanitizeCandidates(list);
        }
    }

    void initFromWeightedMapping(
        const std::unordered_map<char, std::vector<PinyinKeyCandidate>>
            &weightedMapping) {
        candidateMap_.clear();
        correctionMap_.clear();
        pinyinMap_.clear();
        pinyinMapBuilt_ = false;
        for (const auto &[rawKey, rawCands] : weightedMapping) {
            const char typedKey = fcitx::charutils::tolower(rawKey);
            auto &merged = candidateMap_[typedKey];
            merged.insert(merged.end(), rawCands.begin(), rawCands.end());
        }
        for (auto iter = candidateMap_.begin(); iter != candidateMap_.end();) {
            iter->second = sanitizeCandidates(iter->second);
            if (iter->second.empty()) {
                iter = candidateMap_.erase(iter);
                continue;
            }
            const char typedKey = iter->first;
            for (const auto &cand : iter->second) {
                if (cand.key == typedKey) {
                    continue;
                }
                auto &mistyped = correctionMap_[cand.key];
                if (std::ranges::find(mistyped, typedKey) == mistyped.end()) {
                    mistyped.push_back(typedKey);
                }
            }
            ++iter;
        }
    }

    void initFromLayout(std::span<const PinyinKeyPosition> layout,
                        float keyWidth, float keyHeight, float sigma,
                        float maxDistance, size_t maxNeighbors) {
        layout_.assign(layout.begin(), layout.end());
        keyWidth_ =
            keyWidth > 0.0F && std::isfinite(keyWidth) ? keyWidth : 1.0F;
        keyHeight_ =
            keyHeight > 0.0F && std::isfinite(keyHeight) ? keyHeight : 1.0F;
        sigma_ = sigma > 0.0F && std::isfinite(sigma)
                     ? sigma
                     : PinyinCorrectionProfile::defaultSigma;
        if (std::isnan(maxDistance)) {
            maxDistance_ = PinyinCorrectionProfile::defaultMaxDistance;
        } else if (maxDistance > 0.0F && std::isfinite(maxDistance)) {
            maxDistance_ = maxDistance;
        } else {
            maxDistance_ = 0.0F;
        }
        maxNeighbors_ = maxNeighbors;

        std::unordered_map<char, std::vector<PinyinKeyCandidate>>
            weightedMapping;
        const size_t maxCandidates = maxNeighbors_ > 0 ? maxNeighbors_ + 1 : 0;
        auto preserveSelfAndLimit =
            [maxCandidates](std::vector<PinyinKeyCandidate> &cands, char key) {
                auto selfIter =
                    std::ranges::find(cands, key, &PinyinKeyCandidate::key);
                if (selfIter == cands.end()) {
                    cands.insert(cands.begin(), PinyinKeyCandidate{key, 1.0F});
                } else if (selfIter != cands.begin()) {
                    std::rotate(cands.begin(), selfIter, std::next(selfIter));
                }
                if (maxCandidates > 0 && cands.size() > maxCandidates) {
                    cands.resize(maxCandidates);
                }
            };
        for (const auto &pos : layout_) {
            if (pos.key == '\0' || !std::isfinite(pos.x) ||
                !std::isfinite(pos.y)) {
                continue;
            }
            const char key = fcitx::charutils::tolower(pos.key);
            auto cands =
                computeCandidatesAt(layout_, keyWidth_, keyHeight_, sigma_,
                                    pos.x, pos.y, maxDistance_, maxCandidates);
            preserveSelfAndLimit(cands, key);
            auto &dst = weightedMapping[key];
            if (dst.empty()) {
                dst = std::move(cands);
            } else {
                dst.insert(dst.end(), cands.begin(), cands.end());
                dst = sanitizeCandidates(dst);
                preserveSelfAndLimit(dst, key);
            }
        }
        initFromWeightedMapping(weightedMapping);
    }
};

PinyinCorrectionProfile::PinyinCorrectionProfile(
    BuiltinPinyinCorrectionProfile profile)
    : d_ptr(std::make_unique<PinyinCorrectionProfilePrivate>()) {
    FCITX_D();
    switch (profile) {
    case BuiltinPinyinCorrectionProfile::Qwerty: {
        d->initFromLegacyMapping(
            mappingFromRows({"qwertyuiop", "asdfghjkl", "zxcvbnm"}));
        break;
    }
    case BuiltinPinyinCorrectionProfile::Qwerty2D: {
        auto layout = qwerty2DLayout();
        d->initFromLayout(layout, 1.0F, 1.0F, defaultSigma, defaultMaxDistance,
                          6);
        break;
    }
    default:
        break;
    }
}

PinyinCorrectionProfile::PinyinCorrectionProfile(
    const std::unordered_map<char, std::vector<char>> &mapping)
    : d_ptr(std::make_unique<PinyinCorrectionProfilePrivate>()) {
    FCITX_D();
    d->initFromLegacyMapping(mapping);
}

PinyinCorrectionProfile::PinyinCorrectionProfile(
    WeightedMappingTag /*tag*/,
    const std::unordered_map<char, std::vector<PinyinKeyCandidate>>
        &weightedMapping)
    : d_ptr(std::make_unique<PinyinCorrectionProfilePrivate>()) {
    FCITX_D();
    d->initFromWeightedMapping(weightedMapping);
}

PinyinCorrectionProfile::PinyinCorrectionProfile(
    std::span<const PinyinKeyPosition> layout, float keyWidth, float keyHeight,
    float sigma, float maxDistance, size_t maxNeighbors)
    : d_ptr(std::make_unique<PinyinCorrectionProfilePrivate>()) {
    FCITX_D();
    d->initFromLayout(layout, keyWidth, keyHeight, sigma, maxDistance,
                      maxNeighbors);
}

PinyinCorrectionProfile::~PinyinCorrectionProfile() = default;

const PinyinMap &PinyinCorrectionProfile::pinyinMap() const {
    FCITX_D();
    if (!d->pinyinMapBuilt_) {
        buildPinyinMapFromCorrectionMap(d->pinyinMap_, d->correctionMap_);
        d->pinyinMapBuilt_ = true;
    }
    return d->pinyinMap_;
}

const std::unordered_map<char, std::vector<char>> &
PinyinCorrectionProfile::correctionMap() const {
    FCITX_D();
    return d->correctionMap_;
}

std::span<const PinyinKeyCandidate>
PinyinCorrectionProfile::candidates(char key) const {
    FCITX_D();
    auto iter = d->candidateMap_.find(fcitx::charutils::tolower(key));
    if (iter == d->candidateMap_.end()) {
        return {};
    }
    return iter->second;
}

std::vector<PinyinKeyCandidate>
PinyinCorrectionProfile::candidatesAt(float x, float y) const {
    FCITX_D();
    const size_t maxCandidates =
        d->maxNeighbors_ > 0 ? d->maxNeighbors_ + 1 : 0;
    return computeCandidatesAt(d->layout_, d->keyWidth_, d->keyHeight_,
                               d->sigma_, x, y, d->maxDistance_, maxCandidates);
}

std::vector<PinyinKeyCandidate>
PinyinCorrectionProfile::candidatesAt(float x, float y, float maxDistance,
                                      size_t maxCandidates) const {
    FCITX_D();
    return computeCandidatesAt(d->layout_, d->keyWidth_, d->keyHeight_,
                               d->sigma_, x, y, maxDistance, maxCandidates);
}
} // namespace libime
