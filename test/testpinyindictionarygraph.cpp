/*
 * SPDX-FileCopyrightText: 2026 Shingo <boomker@users.noreply.github.com>
 * SPDX-FileCopyrightText: 2026 CSSlayer <wengxt@gmail.com>
 *
 * SPDX-License-Identifier: LGPL-2.1-or-later
 */
#include <algorithm>
#include <cstddef>
#include <memory>
#include <string>
#include <string_view>
#include <tuple>
#include <unordered_set>
#include <utility>
#include <vector>
#include <fcitx-utils/log.h>
#include "libime/core/dictionary.h"
#include "libime/core/lattice.h"
#include "libime/core/segmentgraph.h"
#include "libime/core/userlanguagemodel.h"
#include "libime/pinyin/pinyincontext.h"
#include "libime/pinyin/pinyindictionary.h"
#include "libime/pinyin/pinyinime.h"
#include "libime/pinyin/pinyinmatchstate.h"
#include "libime/pinyin/shuangpinprofile.h"

using namespace libime;

namespace {

using Match = std::tuple<std::vector<size_t>, std::string, float>;
using Matches = std::vector<Match>;
using Nodes = std::unordered_set<const SegmentGraphNode *>;

Matches match(const PinyinDictionary &dict, const SegmentGraph &graph,
              const Nodes &ignore = {}, PinyinMatchState *state = nullptr) {
    Matches result;
    dict.matchPrefix(
        graph,
        [&result](const SegmentGraphPath &path, WordNode &word, float cost,
                  std::unique_ptr<LatticeNodeData>) {
            std::vector<size_t> indices;
            for (const auto *node : path) {
                indices.push_back(node->index());
            }
            result.emplace_back(std::move(indices), word.word(), cost);
        },
        ignore, state);
    return result;
}

bool contains(const Matches &matches, const std::string &word,
              const std::vector<size_t> &path) {
    return std::any_of(matches.begin(), matches.end(), [&](const auto &entry) {
        return std::get<0>(entry) == path && std::get<1>(entry) == word;
    });
}

SegmentGraph makeGraph(std::string suffix = {}) {
    SegmentGraph graph("xian" + suffix);
    // Queue the shared endpoint first: it must wait for the other predecessor.
    graph.addNext(0, 4);
    graph.addNext(0, 2);
    graph.addNext(2, 4);
    if (!suffix.empty()) {
        graph.addNext(4, graph.size());
    }
    return graph;
}

SegmentGraph makeRepeatedXianGraph(size_t repeat, std::string suffix = {}) {
    std::string data;
    data.reserve(repeat * 4 + suffix.size());
    for (size_t i = 0; i < repeat; ++i) {
        data += "xian";
    }
    data += suffix;
    SegmentGraph graph(std::move(data));
    for (size_t i = 0; i < repeat; ++i) {
        const size_t base = i * 4;
        graph.addNext(base, base + 4);
        graph.addNext(base, base + 2);
        graph.addNext(base + 2, base + 4);
    }
    if (!suffix.empty()) {
        graph.addNext(repeat * 4, graph.size());
    }
    return graph;
}

void addWords(PinyinDictionary &dict) {
    for (const auto &[pinyin, word] : {std::pair{"xi", "西"},
                                       {"an", "安"},
                                       {"xian", "先"},
                                       {"xi'an", "西安"},
                                       {"hao", "好"},
                                       {"ni", "你"},
                                       {"xian'hao", "先好"},
                                       {"xi'an'hao", "西安好"},
                                       {"xian'ni", "先你"},
                                       {"xi'an'ni", "西安你"}}) {
        dict.addWord(PinyinDictionary::SystemDict, pinyin, word, -1.0F);
    }
}

void testConvergingPaths() {
    PinyinDictionary dict;
    addWords(dict);
    auto graph = makeGraph();
    const auto matches = match(dict, graph);
    FCITX_ASSERT(contains(matches, "先", {0, 4}));
    FCITX_ASSERT(contains(matches, "西安", {0, 2, 4}));
    FCITX_ASSERT(contains(matches, "安", {2, 4}));
    // Duplicate traversal must not cause duplicate dictionary callbacks.
    FCITX_ASSERT(std::count(matches.begin(), matches.end(),
                            Match{{0, 2, 4}, "西安", -1.0F}) == 1);

    Nodes ignore{&graph.node(4)};
    FCITX_ASSERT(!contains(match(dict, graph, ignore), "西安", {0, 2, 4}));
}

void testCachedPrefixEdits() {
    PinyinIME ime(std::make_unique<PinyinDictionary>(),
                  std::make_unique<UserLanguageModel>());
    ime.setFuzzyFlags(PinyinFuzzyFlag::None);
    addWords(*ime.dict());
    PinyinContext context(&ime);
    PinyinMatchState state(&context);
    auto graph = makeGraph();
    FCITX_ASSERT(match(*ime.dict(), graph, {}, &state) ==
                 match(*ime.dict(), graph));

    for (const auto *suffix : {"hao", "ni", "", "hao"}) {
        Nodes retained;
        for (size_t i = 0; i <= graph.size(); ++i) {
            for (const auto &node : graph.nodes(i)) {
                retained.insert(&node);
            }
        }
        auto replacement = makeGraph(suffix);
        graph.merge(replacement, [&](const Nodes &discarded) {
            state.discardNode(discarded);
            for (const auto *node : discarded) {
                retained.erase(node);
            }
        });
        FCITX_ASSERT(retained.contains(&graph.start()));
        const auto incremental = match(*ime.dict(), graph, retained, &state);
        const auto fresh = match(*ime.dict(), graph, retained);
        // Compare order, word, segmentation and cost, including every reading.
        FCITX_ASSERT(incremental == fresh);
        FCITX_ASSERT(!incremental.empty());
        if (std::string_view(suffix) == "hao") {
            FCITX_ASSERT(contains(incremental, "先好", {0, 4, 7}));
            FCITX_ASSERT(contains(incremental, "西安好", {0, 2, 4, 7}));
        }
    }
}

void testLongConvergingGraph() {
    PinyinIME ime(std::make_unique<PinyinDictionary>(),
                  std::make_unique<UserLanguageModel>());
    ime.setFuzzyFlags(PinyinFuzzyFlag::None);
    addWords(*ime.dict());
    PinyinContext context(&ime);
    PinyinMatchState state(&context);

    // 121 nodes with 30 diamonds, i.e. 2^30 distinct paths through the graph.
    const auto graph = makeRepeatedXianGraph(30);
    const auto matches = match(*ime.dict(), graph, {}, &state);
    FCITX_ASSERT(contains(matches, "先", {0, 4}));
    FCITX_ASSERT(contains(matches, "西安", {0, 2, 4}));
    FCITX_ASSERT(contains(matches, "先", {60, 64}));
    FCITX_ASSERT(contains(matches, "西安", {116, 118, 120}));

    SegmentGraph incrementalGraph;
    PinyinMatchState incrementalState(&context);
    for (size_t repeat = 1; repeat <= 30; ++repeat) {
        for (const auto *suffix : {"xi", ""}) {
            Nodes retained;
            for (size_t i = 0; i <= incrementalGraph.size(); ++i) {
                for (const auto &node : incrementalGraph.nodes(i)) {
                    retained.insert(&node);
                }
            }
            auto replacement = makeRepeatedXianGraph(repeat, suffix);
            incrementalGraph.merge(replacement, [&](const Nodes &discarded) {
                incrementalState.discardNode(discarded);
                for (const auto *node : discarded) {
                    retained.erase(node);
                }
            });
            PinyinMatchState freshState(&context);
            FCITX_ASSERT(
                match(*ime.dict(), incrementalGraph, retained,
                      &incrementalState) ==
                match(*ime.dict(), incrementalGraph, retained, &freshState));
        }
    }
}

void testLongWordCacheWithSeparators() {
    PinyinIME ime(std::make_unique<PinyinDictionary>(),
                  std::make_unique<UserLanguageModel>());
    ime.setFuzzyFlags(PinyinFuzzyFlag::None);
    ime.setPartialLongWordLimit(4);
    for (const auto &[pinyin, word] : {std::pair{"ni", "你"},
                                       {"hao", "好"},
                                       {"shi", "世"},
                                       {"jie", "界"},
                                       {"ni'hao'shi'jie", "你好世界"},
                                       {"ni'hao'shi'jie'a", "你好世界啊"}}) {
        ime.dict()->addWord(PinyinDictionary::SystemDict, pinyin, word, -1.0F);
    }

    // 3 syllables (< limit 4) must not trigger long-word prediction even when
    // separators increase SegmentGraph path node count, and cached 3-syllable
    // lookups without separators must match lookups with separators.
    PinyinContext c1(&ime);
    c1.type("ni'hao'shi");
    FCITX_ASSERT(!c1.candidateSet().contains("你好世界"));

    PinyinContext c2(&ime);
    c2.type("nihaoshi");
    FCITX_ASSERT(!c2.candidateSet().contains("你好世界"));
    c2.erase(1, c2.size());
    c2.type("i'hao'shi");
    FCITX_ASSERT(!c2.candidateSet().contains("你好世界"));

    // 4 syllables (>= limit 4) must match 5-syllable long words both with and
    // without separators.
    c2.clear();
    c2.type("nihaoshijie");
    FCITX_ASSERT(c2.candidateSet().contains("你好世界啊"));
    c2.erase(1, c2.size());
    c2.type("i'hao'shi'jie");
    FCITX_ASSERT(c2.candidateSet().contains("你好世界啊"));
}

void testDictFlagsAndMidInputInvalidation() {
    PinyinIME ime(std::make_unique<PinyinDictionary>(),
                  std::make_unique<UserLanguageModel>());
    ime.setFuzzyFlags(PinyinFuzzyFlag::Inner);
    ime.setShuangpinProfile(
        std::make_shared<ShuangpinProfile>(ShuangpinBuiltinProfile::Xiaohe));
    for (const auto &[pinyin, word] : {std::pair{"ni", "你"},
                                       {"hao", "好"},
                                       {"ma", "吗"},
                                       {"bing'qi'lin", "冰淇淋"}}) {
        ime.dict()->addWord(PinyinDictionary::SystemDict, pinyin, word, -1.0F);
    }
    ime.dict()->addEmptyDict();
    const size_t extraIdx = PinyinDictionary::UserDict + 1;
    ime.dict()->addWord(extraIdx, "ni'hao", "特词", -0.5F);

    PinyinContext c(&ime);
    c.type("nihao");
    FCITX_ASSERT(c.candidateSet().contains("特词"));

    // Toggling dictionary flags while input is non-empty must invalidate cached
    // match/lattice state immediately.
    ime.dict()->setFlags(extraIdx, PinyinDictFlag::Disabled);
    FCITX_ASSERT(!c.candidateSet().contains("特词"));

    c.type("ma");
    ime.dict()->setFlags(extraIdx, PinyinDictFlag::FullMatch);
    FCITX_ASSERT(!c.candidateSet().contains("特词"));

    c.erase(5, 7);
    FCITX_ASSERT(c.candidateSet().contains("特词"));

    // Adding a word mid-input must refresh candidates immediately.
    ime.dict()->addWord(extraIdx, "ni'hao", "新词", -0.5F);
    FCITX_ASSERT(c.candidateSet().contains("新词"));

    // Removing dictionaries mid-input must drop their candidates immediately
    // and not leave dangling trie pointers on subsequent incremental edits.
    ime.dict()->setFlags(extraIdx, PinyinDictFlag::NoFlag);
    ime.dict()->addEmptyDict();
    ime.dict()->addWord(extraIdx + 1, "ni'hao", "次词", -0.5F);
    c.clear();
    c.type("ni");
    ime.dict()->removeFrom(extraIdx);
    c.type("hao");
    FCITX_ASSERT(!c.candidateSet().contains("特词"));
    FCITX_ASSERT(!c.candidateSet().contains("新词"));
    FCITX_ASSERT(!c.candidateSet().contains("次词"));
    FCITX_ASSERT(c.candidateSet().contains("你"));
    c.erase(1, c.size());
    c.type("ihao");
    FCITX_ASSERT(!c.candidateSet().contains("特词"));
    FCITX_ASSERT(c.candidateSet().contains("你"));

    // Switching shuangpin mode mid-input must rebuild graph and lattice.
    c.clear();
    c.type("bkqilb");
    FCITX_ASSERT(!c.candidateSet().contains("冰淇淋"));
    c.setUseShuangpin(true);
    FCITX_ASSERT(c.candidateSet().contains("冰淇淋"));
}

} // namespace

int main() {
    testConvergingPaths();
    testCachedPrefixEdits();
    testLongConvergingGraph();
    testLongWordCacheWithSeparators();
    testDictFlagsAndMidInputInvalidation();
    return 0;
}
