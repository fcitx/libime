/*
 * SPDX-FileCopyrightText: 2017-2017 CSSlayer <wengxt@gmail.com>
 *
 * SPDX-License-Identifier: LGPL-2.1-or-later
 */
#ifndef _FCITX_LIBIME_PINYIN_PINYINMATCHSTATE_P_H_
#define _FCITX_LIBIME_PINYIN_PINYINMATCHSTATE_P_H_

#include <cassert>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>
#include <boost/container/small_vector.hpp>
#include <boost/container_hash/hash.hpp>
#include <fcitx-utils/macros.h>
#include <libime/core/lattice.h>
#include <libime/core/lrucache.h>
#include <libime/pinyin/pinyindictionary.h>
#include <libime/pinyin/pinyinmatchstate.h>
#include "libime/core/languagemodel.h"
#include "libime/core/segmentgraph.h"
#include "pinyindata_p.h"
#include "pinyinencoder_p.h"

namespace libime {

struct PinyinTriePosition {
    uint64_t pos = 0;
    float extraCost = 0.0F;
    bool isCorrection = false;
};
using PinyinTriePositions = std::vector<PinyinTriePosition>;

// Matching result for a specific PinyinTrie.
struct MatchedPinyinTrieNodes {
    MatchedPinyinTrieNodes(const PinyinTrie *trie, size_t size)
        : trie_(trie), size_(size) {}
    FCITX_INLINE_DEFINE_DEFAULT_DTOR_COPY_AND_MOVE(MatchedPinyinTrieNodes)

    const PinyinTrie *trie_;
    PinyinTriePositions triePositions_;

    // Size of syllables.
    size_t size_;
};

// A cache to store the matched word, encoded Full Pinyin for this word and the
// adjustment score.
struct PinyinMatchResult {
    PinyinMatchResult(std::string_view s, float value,
                      std::string_view encodedPinyin, bool isCorrection)
        : word_(s, InvalidWordIndex), value_(value),
          encodedPinyin_(encodedPinyin), isCorrection_(isCorrection) {}
    WordNode word_;
    float value_ = 0.0F;
    std::string encodedPinyin_;
    bool isCorrection_ = false;
};

// class to store current SegmentGraphPath leads to this match and the match
// reuslt.
struct MatchedPinyinPath {
    MatchedPinyinPath(const PinyinTrie *trie, size_t size,
                      SegmentGraphPath path, PinyinDictFlags flags)
        : result_(std::make_shared<MatchedPinyinTrieNodes>(trie, size)),
          path_(std::move(path)), flags_(flags) {}

    MatchedPinyinPath(std::shared_ptr<MatchedPinyinTrieNodes> result,
                      SegmentGraphPath path, PinyinDictFlags flags)
        : result_(std::move(result)), path_(std::move(path)), flags_(flags) {}

    FCITX_INLINE_DEFINE_DEFAULT_DTOR_COPY_AND_MOVE(MatchedPinyinPath)

    auto &triePositions() { return result_->triePositions_; }
    const auto &triePositions() const { return result_->triePositions_; }
    const PinyinTrie *trie() const { return result_->trie_; }

    // Size of syllables. not necessarily equal to size of path_, because there
    // may be separators.
    auto size() const { return result_->size_; }

    std::shared_ptr<MatchedPinyinTrieNodes> result_;
    SegmentGraphPath path_;
    PinyinDictFlags flags_;
};

using PinyinCacheKey = boost::container::small_vector<uint16_t, 16>;

class PinyinCacheKeyHasher {
public:
    explicit PinyinCacheKeyHasher(const SegmentGraph &graph,
                                  const PinyinContext *context = nullptr)
        : graph_(graph), context_(context) {}

    using is_transparent = void;

    size_t operator()(const PinyinCacheKey &key) const {
        boost::hash<uint16_t> hasher;

        size_t seed = 0;
        for (uint16_t token : key) {
            boost::hash_combine(seed, hasher(token));
        }
        return seed;
    }

    PinyinCacheKey keyFor(const SegmentGraphPath &path) const;

    size_t operator()(const SegmentGraphPath &path) const;

private:
    const SegmentGraph &graph_;
    const PinyinContext *context_ = nullptr;
};

class PinyinCacheKeyEqual {
public:
    explicit PinyinCacheKeyEqual(const SegmentGraph &graph,
                                 const PinyinContext *context = nullptr)
        : graph_(graph), context_(context) {}

    using is_transparent = void;

    bool operator()(const PinyinCacheKey &lhs,
                    const PinyinCacheKey &rhs) const {
        return lhs == rhs;
    }

    bool operator()(const SegmentGraphPath &path,
                    const PinyinCacheKey &key) const;

    bool operator()(const PinyinCacheKey &key,
                    const SegmentGraphPath &path) const {
        return (*this)(path, key);
    }

private:
    const SegmentGraph &graph_;
    const PinyinContext *context_ = nullptr;
};

// A list of all search paths
using MatchedPinyinPaths = std::vector<MatchedPinyinPath>;

// Map from SegmentGraphNode to Search Paths.
using NodeToMatchedPinyinPathsMap =
    std::unordered_map<const SegmentGraphNode *, MatchedPinyinPaths>;

// A cache for all PinyinTries. From a token key to its matched PinyinTrieNode.
using PinyinTrieNodeCache = std::unordered_map<
    const PinyinTrie *,
    LRUCache<PinyinCacheKey, std::shared_ptr<MatchedPinyinTrieNodes>,
             PinyinCacheKeyHasher, PinyinCacheKeyEqual>>;

// A cache for PinyinMatchResult.
using PinyinMatchResultCache =
    std::unordered_map<const PinyinTrie *,
                       LRUCache<PinyinCacheKey, std::vector<PinyinMatchResult>,
                                PinyinCacheKeyHasher, PinyinCacheKeyEqual>>;

class PinyinMatchStatePrivate {
public:
    // Token layout inside PinyinCacheKey (uint16_t):
    //   0x0000                          : segment boundary separator
    //   0x0001..0x00FF                  : deterministic static ASCII byte
    //   pinnedTokenBase..dynamicBase-1  : compact validInitialFinal pinned ID
    //   dynamicTokenBase..0xFFFF        : per-keystroke dynamic weight token
    static constexpr uint16_t segmentSeparatorToken = 0x0000;
    static constexpr uint16_t pinnedTokenBase = 0x0100;
    static constexpr uint16_t bareInitialCount = static_cast<uint16_t>(
        PinyinEncoder::lastInitial - PinyinEncoder::firstInitial);
    static constexpr uint16_t dynamicTokenBase =
        pinnedTokenBase + validInitialFinalCount + bareInitialCount;

    PinyinMatchStatePrivate(PinyinContext *context) : context_(context) {}

    static std::optional<PinyinSyllable>
    findPinnedSyllable(const PinyinContext *context, size_t start, size_t end);

    // Return a token >= dynamicTokenBase if graph position has dynamic key
    // weights, or 0 for deterministic static characters.
    static uint16_t dynamicKeyToken(const PinyinContext *context, size_t index);

    static std::vector<NormalizedKeyInput>
    keyInputsForRange(const PinyinContext *context, size_t start, size_t end,
                      std::string_view segment);

    PinyinContext *context_;
    NodeToMatchedPinyinPathsMap matchedPaths_;
    PinyinTrieNodeCache nodeCacheMap_;
    PinyinMatchResultCache matchCacheMap_;
};

inline uint16_t pinyinByteToken(auto ch) {
    return static_cast<uint16_t>(static_cast<unsigned char>(ch));
}

inline uint16_t pinyinPinnedToken(PinyinSyllable syl) {
    if (syl.final() == PinyinFinal::Invalid) {
        const int idx =
            static_cast<int>(syl.initial()) - PinyinEncoder::firstInitial;
        assert(idx >= 0 && idx < PinyinMatchStatePrivate::bareInitialCount);
        return static_cast<uint16_t>(PinyinMatchStatePrivate::pinnedTokenBase +
                                     validInitialFinalCount + idx);
    }
    const int encode =
        ((static_cast<int>(syl.initial()) - PinyinEncoder::firstInitial) *
         (PinyinEncoder::lastLetter - PinyinEncoder::firstFinal + 1)) +
        (static_cast<int>(syl.final()) - PinyinEncoder::firstFinal);
    assert(encode >= 0 &&
           static_cast<size_t>(encode) < validInitialFinalIdTable.first.size());
    const uint16_t id = validInitialFinalIdTable.first[encode];
    assert(id != invalidInitialFinalId);
    return static_cast<uint16_t>(PinyinMatchStatePrivate::pinnedTokenBase + id);
}

inline uint16_t pinyinCacheKeyTokenAt(const PinyinContext *context,
                                      std::string_view data, size_t index) {
    if (const uint16_t tok =
            PinyinMatchStatePrivate::dynamicKeyToken(context, index);
        tok >= PinyinMatchStatePrivate::dynamicTokenBase) {
        return tok;
    }
    return pinyinByteToken(data[index]);
}

template <typename Emit>
inline bool forEachPinyinCacheToken(const SegmentGraph &graph,
                                    const PinyinContext *context,
                                    const SegmentGraphPath &path, Emit &&emit) {
    const auto &data = graph.data();
    auto iter = path.begin();
    while (iter + 1 < path.end()) {
        auto begin = (*iter)->index();
        auto end = (*std::next(iter))->index();
        iter++;
        if (const auto syl = PinyinMatchStatePrivate::findPinnedSyllable(
                context, begin, end)) {
            if (!emit(pinyinPinnedToken(*syl))) {
                return false;
            }
            continue;
        }
        if (data[begin] == '\'') {
            continue;
        }
        while (begin < end) {
            if (!emit(pinyinCacheKeyTokenAt(context, data, begin))) {
                return false;
            }
            begin++;
        }
        if (!emit(PinyinMatchStatePrivate::segmentSeparatorToken)) {
            return false;
        }
    }
    return true;
}

inline PinyinCacheKey
PinyinCacheKeyHasher::keyFor(const SegmentGraphPath &path) const {
    PinyinCacheKey result;
    result.reserve(path.size() + path.back()->index() - path.front()->index() +
                   1);
    forEachPinyinCacheToken(graph_, context_, path, [&result](uint16_t token) {
        result.push_back(token);
        return true;
    });
    return result;
}

inline size_t
PinyinCacheKeyHasher::operator()(const SegmentGraphPath &path) const {
    if (path.size() <= 1) {
        return 0;
    }

    boost::hash<uint16_t> hasher;
    size_t seed = 0;
    forEachPinyinCacheToken(graph_, context_, path,
                            [&hasher, &seed](uint16_t token) {
                                boost::hash_combine(seed, hasher(token));
                                return true;
                            });
    return seed;
}

inline bool PinyinCacheKeyEqual::operator()(const SegmentGraphPath &path,
                                            const PinyinCacheKey &key) const {
    if (path.size() <= 1) {
        return false;
    }

    auto is = key.begin();
    const bool matched = forEachPinyinCacheToken(
        graph_, context_, path, [&is, end = key.end()](uint16_t token) {
            if (is == end || *is != token) {
                return false;
            }
            ++is;
            return true;
        });
    return matched && is == key.end();
}
} // namespace libime

#endif // _FCITX_LIBIME_PINYIN_PINYINMATCHSTATE_P_H_
