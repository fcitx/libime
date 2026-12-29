/*
 * SPDX-FileCopyrightText: 2017-2017 CSSlayer <wengxt@gmail.com>
 *
 * SPDX-License-Identifier: LGPL-2.1-or-later
 */
#ifndef _FCITX_LIBIME_PINYIN_PINYINMATCHSTATE_P_H_
#define _FCITX_LIBIME_PINYIN_PINYINMATCHSTATE_P_H_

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
#include <boost/container_hash/hash.hpp>
#include <fcitx-utils/macros.h>
#include <libime/core/lattice.h>
#include <libime/core/lrucache.h>
#include <libime/pinyin/pinyindictionary.h>
#include <libime/pinyin/pinyinmatchstate.h>
#include "libime/core/languagemodel.h"
#include "libime/core/segmentgraph.h"

namespace libime {

using PinyinTriePosition = std::pair<uint64_t, size_t>;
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

class PinyinStringHasher {
public:
    explicit PinyinStringHasher(const SegmentGraph &graph,
                                const PinyinContext *context = nullptr)
        : graph_(graph), context_(context) {}

    using is_transparent = void;

    size_t operator()(const std::string &s) const {
        boost::hash<char> hasher;

        size_t seed = 0;
        for (char c : s) {
            boost::hash_combine(seed, hasher(c));
        }
        return seed;
    }

    std::string stringFor(const SegmentGraphPath &path) const;

    size_t operator()(const SegmentGraphPath &path) const;

private:
    const SegmentGraph &graph_;
    const PinyinContext *context_ = nullptr;
};

class PinyinStringEqual {
public:
    explicit PinyinStringEqual(const SegmentGraph &graph,
                               const PinyinContext *context = nullptr)
        : graph_(graph), context_(context) {}

    using is_transparent = void;

    bool operator()(const std::string &lhs, const std::string &rhs) const {
        return lhs == rhs;
    }

    bool operator()(const SegmentGraphPath &path, const std::string &s) const;

    bool operator()(const std::string &s, const SegmentGraphPath &path) const {
        return (*this)(path, s);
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

// A cache for all PinyinTries. From a pinyin string to its matched
// PinyinTrieNode
using PinyinTrieNodeCache = std::unordered_map<
    const PinyinTrie *,
    LRUCache<std::string, std::shared_ptr<MatchedPinyinTrieNodes>,
             PinyinStringHasher, PinyinStringEqual>>;

// A cache for PinyinMatchResult.
using PinyinMatchResultCache =
    std::unordered_map<const PinyinTrie *,
                       LRUCache<std::string, std::vector<PinyinMatchResult>,
                                PinyinStringHasher, PinyinStringEqual>>;

class PinyinMatchStatePrivate {
public:
    PinyinMatchStatePrivate(PinyinContext *context) : context_(context) {}

    static std::optional<PinyinSyllable>
    findPinnedSyllable(const PinyinContext *context, size_t start, size_t end);

    PinyinContext *context_;
    NodeToMatchedPinyinPathsMap matchedPaths_;
    PinyinTrieNodeCache nodeCacheMap_;
    PinyinMatchResultCache matchCacheMap_;
};

inline std::string
PinyinStringHasher::stringFor(const SegmentGraphPath &path) const {
    std::string result;
    result.reserve(path.size() + path.back()->index() - path.front()->index() +
                   1);
    const auto &data = graph_.data();
    auto iter = path.begin();
    while (iter + 1 < path.end()) {
        auto begin = (*iter)->index();
        auto end = (*std::next(iter))->index();
        iter++;
        if (const auto syl = PinyinMatchStatePrivate::findPinnedSyllable(
                context_, begin, end)) {
            result.push_back('\x01');
            result.push_back(static_cast<char>(syl->initial()));
            result.push_back(static_cast<char>(syl->final()));
            result.push_back('|');
            continue;
        }
        if (data[begin] == '\'') {
            continue;
        }
        while (begin < end) {
            result.push_back(data[begin]);
            begin++;
        }
        result.push_back('|');
    }
    return result;
}

inline size_t
PinyinStringHasher::operator()(const SegmentGraphPath &path) const {
    if (path.size() <= 1) {
        return 0;
    }

    boost::hash<char> hasher;
    size_t seed = 0;
    const auto &data = graph_.data();
    auto iter = path.begin();
    while (iter + 1 < path.end()) {
        auto begin = (*iter)->index();
        auto end = (*std::next(iter))->index();
        iter++;
        if (const auto syl = PinyinMatchStatePrivate::findPinnedSyllable(
                context_, begin, end)) {
            boost::hash_combine(seed, hasher('\x01'));
            boost::hash_combine(seed,
                                hasher(static_cast<char>(syl->initial())));
            boost::hash_combine(seed, hasher(static_cast<char>(syl->final())));
            boost::hash_combine(seed, hasher('|'));
            continue;
        }
        if (data[begin] == '\'') {
            continue;
        }
        while (begin < end) {
            boost::hash_combine(seed, hasher(data[begin]));
            begin++;
        }
        boost::hash_combine(seed, hasher('|'));
    }
    return seed;
}

inline bool PinyinStringEqual::operator()(const SegmentGraphPath &path,
                                          const std::string &s) const {
    if (path.size() <= 1) {
        return false;
    }

    auto is = s.begin();
    const auto &data = graph_.data();
    auto iter = path.begin();
    while (iter + 1 < path.end() && is != s.end()) {
        auto begin = (*iter)->index();
        auto end = (*std::next(iter))->index();
        iter++;
        if (const auto syl = PinyinMatchStatePrivate::findPinnedSyllable(
                context_, begin, end)) {
            if (std::distance(is, s.end()) < 4 || *is != '\x01' ||
                *(is + 1) != static_cast<char>(syl->initial()) ||
                *(is + 2) != static_cast<char>(syl->final()) ||
                *(is + 3) != '|') {
                return false;
            }
            is += 4;
            continue;
        }
        if (data[begin] == '\'') {
            continue;
        }
        while (begin < end && is != s.end()) {
            if (*is != data[begin]) {
                return false;
            }
            is++;
            begin++;
        }
        if (begin != end) {
            return false;
        }

        if (is == s.end() || *is != '|') {
            return false;
        }
        is++;
    }
    return iter + 1 == path.end() && is == s.end();
}
} // namespace libime

#endif // _FCITX_LIBIME_PINYIN_PINYINMATCHSTATE_P_H_
