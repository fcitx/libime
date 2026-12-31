/*
 * SPDX-FileCopyrightText: 2024-2024 CSSlayer <wengxt@gmail.com>
 *
 * SPDX-License-Identifier: LGPL-2.1-or-later
 */
#ifndef _FCITX_LIBIME_PINYIN_PINYINCORRECTIONPROFILE_H_
#define _FCITX_LIBIME_PINYIN_PINYINCORRECTIONPROFILE_H_

#include <cstddef>
#include <memory>
#include <span>
#include <unordered_map>
#include <vector>
#include <fcitx-utils/macros.h>
#include <libime/pinyin/libimepinyin_export.h>
#include <libime/pinyin/pinyindata.h>
#include <libime/pinyin/pinyinencoder.h>

namespace libime {

/**
 * Built-in pinyin profile mapping
 *
 * @since 1.1.7
 */
enum class BuiltinPinyinCorrectionProfile {
    /**
     * Pinyin correction based on qwerty keyboard
     */
    Qwerty,
    /**
     * Pinyin correction based on 2D staggered qwerty keyboard layout
     */
    Qwerty2D,
};

/**
 * 2D center position of a key on a keyboard layout (in layout units, e.g.
 * key-pitch or pixels).
 */
struct LIBIMEPINYIN_EXPORT PinyinKeyPosition {
    char key = '\0';
    float x = 0.0F;
    float y = 0.0F;

    bool operator==(const PinyinKeyPosition &other) const = default;
};

class PinyinCorrectionProfilePrivate;

/**
 * Class that holds updated Pinyin correction mapping based on correction
 * mapping.
 * @since 1.1.7
 */
class LIBIMEPINYIN_EXPORT PinyinCorrectionProfile {
public:
    /**
     * Default Gaussian standard deviation (in normalized key-pitch units).
     *
     * The 2D Gaussian weight is w(d) = exp(-d^2 / (2 * sigma^2)), which is
     * converted to a log10 penalty during decoding. To match the legacy
     * 10 * log10(0.5) = log10(2^-10) penalty at unit distance (d = 1.0):
     *   exp(-1 / (2 * sigma^2)) = 2^-10 = exp(-10 * ln 2)
     *   => 1 / (2 * sigma^2) = 10 * ln 2
     *   => sigma = 1 / sqrt(20 * ln 2) ~= 0.26857913
     */
    static constexpr float defaultSigma = 0.26857913F;

    /**
     * Default normalized cutoff radius (in key-pitch units).
     *
     * For staggered 2D QWERTY (row offsets 0 / 0.25 / 0.75), the farthest
     * direct neighbor is at d = 1.25 and the nearest non-adjacent key is at
     * d = 1.60, so 1.4 cleanly separates direct neighbors from non-neighbors.
     */
    static constexpr float defaultMaxDistance = 1.4F;

    /**
     * Construct the profile based on builtin layout.
     *
     * @param profile built-in profile
     */
    explicit PinyinCorrectionProfile(BuiltinPinyinCorrectionProfile profile);

    /**
     * Construct the profile based on customized mapping.
     *
     * E.g. w may be corrected to q,e, the mapping will contain {'w': ['q',
     * 'e']}.
     *
     * @param mapping pinyin character and the corresponding possible wrong key.
     */
    explicit PinyinCorrectionProfile(
        const std::unordered_map<char, std::vector<char>> &mapping);

    /**
     * Tag type to select the per-input-key weighted mapping constructor without
     * ambiguity against legacy braced-init mappings.
     */
    struct WeightedMappingTag {
        explicit WeightedMappingTag() = default;
    };
    static constexpr WeightedMappingTag weightedMapping{};

    /**
     * Construct the profile based on per-input-key weighted candidates.
     *
     * Maps a typed key to possible intended pinyin characters with positive
     * linear weights.
     *
     * @param tag pass PinyinCorrectionProfile::weightedMapping.
     * @param weightedMapping typed key to candidate letters and weights.
     */
    explicit PinyinCorrectionProfile(
        WeightedMappingTag tag,
        const std::unordered_map<char, std::vector<PinyinKeyCandidate>>
            &weightedMapping);

    /**
     * Construct the profile from 2D key positions using a 2D Gaussian model.
     *
     * Coordinates are normalized by (keyWidth, keyHeight), so layout positions
     * may be in either unit key-pitch coordinates (default 1.0 x 1.0) or pixel
     * coordinates (e.g. 40 x 60 for a virtual keyboard).
     *
     * @param layout key coordinates on the keyboard layout.
     * @param keyWidth horizontal key pitch in layout units (must be > 0).
     * @param keyHeight vertical key pitch in layout units (must be > 0).
     * @param sigma Gaussian standard deviation in normalized key-pitch units.
     * @param maxDistance maximum normalized distance
     * sqrt((dx/keyWidth)^2 + (dy/keyHeight)^2) to consider a neighbor (<= 0
     * disables the cutoff).
     * @param maxNeighbors maximum number of neighbor keys per key (0 for
     * unlimited).
     */
    explicit PinyinCorrectionProfile(std::span<const PinyinKeyPosition> layout,
                                     float keyWidth = 1.0F,
                                     float keyHeight = 1.0F,
                                     float sigma = defaultSigma,
                                     float maxDistance = defaultMaxDistance,
                                     size_t maxNeighbors = 6);

    virtual ~PinyinCorrectionProfile();

    /**
     * Return the updated pinyin map
     *
     * New entries will be marked with PinyinFuzzyFlag::Correction
     *
     * @deprecated Prefer candidates() / candidatesAt() with the online
     * weighted matching pipeline instead of pre-expanding a full PinyinMap.
     * @see getPinyinMapV2
     */
    LIBIMEPINYIN_DEPRECATED const PinyinMap &pinyinMap() const;
    /**
     * Return the correction mapping.
     *
     * E.g. w may be corrected to q,e, the mapping will contain {'w': ['q',
     * 'e']}.
     *
     * @see getPinyinMapV2
     */
    const std::unordered_map<char, std::vector<char>> &correctionMap() const;

    /**
     * Return weighted candidate keys for a typed key, sorted by descending
     * weight. Returns an empty span if the key is not configured.
     */
    std::span<const PinyinKeyCandidate> candidates(char key) const;

    /**
     * Return weighted candidate keys around a 2D coordinate (x, y) using the
     * profile's configured layout geometry, cutoff distance, and neighbor
     * limit. Returns an empty vector if this profile has no 2D layout.
     *
     * @param x coordinate along the horizontal axis (in layout units).
     * @param y coordinate along the vertical axis (in layout units).
     */
    std::vector<PinyinKeyCandidate> candidatesAt(float x, float y) const;

    /**
     * Return weighted candidate keys around a 2D coordinate (x, y) with an
     * explicit normalized cutoff radius and candidate count limit. Returns an
     * empty vector if this profile has no 2D layout.
     *
     * @param x coordinate along the horizontal axis (in layout units).
     * @param y coordinate along the vertical axis (in layout units).
     * @param maxDistance maximum normalized distance (in key-pitch units; <= 0
     * disables the cutoff).
     * @param maxCandidates maximum number of candidates to return (0 for
     * unlimited).
     */
    std::vector<PinyinKeyCandidate> candidatesAt(float x, float y,
                                                 float maxDistance,
                                                 size_t maxCandidates) const;

private:
    FCITX_DECLARE_PRIVATE(PinyinCorrectionProfile);
    std::unique_ptr<PinyinCorrectionProfilePrivate> d_ptr;
};

} // namespace libime

#endif
