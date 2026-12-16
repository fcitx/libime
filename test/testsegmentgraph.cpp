/*
 * SPDX-FileCopyrightText: 2026 Shingo <boomker@users.noreply.github.com>
 * SPDX-FileCopyrightText: 2026 CSSlayer <wengxt@gmail.com>
 *
 * SPDX-License-Identifier: LGPL-2.1-or-later
 */
#include <cstddef>
#include <optional>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>
#include <fcitx-utils/log.h>
#include "libime/core/segmentgraph.h"

using namespace libime;

namespace {

SegmentGraph
makeDiamondGraph(std::string data,
                 std::optional<size_t> unbranchedAt = std::nullopt) {
    FCITX_ASSERT(data.size() % 2 == 0);
    SegmentGraph graph(std::move(data));
    for (size_t i = 0; i < graph.size(); i += 2) {
        graph.addNext(i, i + 2);
        if (!unbranchedAt || i != *unbranchedAt) {
            graph.addNext(i, i + 1);
            graph.addNext(i + 1, i + 2);
        }
    }
    return graph;
}

// Verify both the merged graph and the exact boundary of the reused prefix.
void checkMerge(SegmentGraph &graph, SegmentGraph &replacement, size_t since) {
    std::vector<const SegmentGraphNode *> expectedNodes(replacement.size() + 1);
    std::vector<std::vector<size_t>> expectedEdges(replacement.size() + 1);
    std::unordered_set<const SegmentGraphNode *> expectedDiscard;
    const auto expectedData = replacement.data();
    for (size_t i = 0; i <= replacement.size(); ++i) {
        if (replacement.nodes(i).empty()) {
            continue;
        }
        expectedNodes[i] = i < since ? &graph.node(i) : &replacement.node(i);
        for (const auto &next : replacement.node(i).nexts()) {
            expectedEdges[i].push_back(next.index());
        }
    }
    for (size_t i = since; i <= graph.size(); ++i) {
        for (const auto &node : graph.nodes(i)) {
            expectedDiscard.insert(&node);
        }
    }

    size_t callbacks = 0;
    graph.merge(replacement, [&](const auto &discarded) {
        ++callbacks;
        FCITX_ASSERT(discarded == expectedDiscard);
    });
    FCITX_ASSERT(callbacks == 1);
    FCITX_ASSERT(graph.data() == expectedData);
    FCITX_ASSERT(graph.checkGraph());
    for (size_t i = 0; i <= graph.size(); ++i) {
        if (!expectedNodes[i]) {
            FCITX_ASSERT(graph.nodes(i).empty());
            continue;
        }
        FCITX_ASSERT(&graph.node(i) == expectedNodes[i]);
        std::vector<size_t> edges;
        for (const auto &next : graph.node(i).nexts()) {
            edges.push_back(next.index());
        }
        FCITX_ASSERT(edges == expectedEdges[i]);
    }
}

void testConvergingPaths() {
    // Only 129 nodes, but 2^64 paths: enumerating paths cannot finish in time.
    auto graph = makeDiamondGraph(std::string(128, 'a'));
    auto identical = makeDiamondGraph(std::string(128, 'a'));
    checkMerge(graph, identical, 129);

    auto appended = makeDiamondGraph(std::string(130, 'a'));
    checkMerge(graph, appended, 128);
    auto shortened = makeDiamondGraph(std::string(128, 'a'));
    checkMerge(graph, shortened, 128);
}

void testEarliestDifference() {
    SegmentGraph graph("aaaaaaaaa");
    graph.addNext(0, 1);
    graph.addNext(0, 2);
    graph.addNext(1, 7);
    graph.addNext(2, 4);
    graph.addNext(4, 7);
    graph.addNext(7, 9);

    SegmentGraph replacement("aaaaaaaaa");
    replacement.addNext(0, 1);
    replacement.addNext(0, 2);
    replacement.addNext(1, 7);
    replacement.addNext(2, 4);
    replacement.addNext(4, 6);
    replacement.addNext(6, 7);
    replacement.addNext(7, 8);
    replacement.addNext(8, 9);
    // Node 7 is queued first, but the mismatch at node 4 must be found first.
    checkMerge(graph, replacement, 4);
}

void testChangedEdgesAndText() {
    auto graph = makeDiamondGraph("aaaaaaaa");
    auto fewerEdges = makeDiamondGraph("aaaaaaaa", 2);
    checkMerge(graph, fewerEdges, 2);

    auto original = makeDiamondGraph("aaaaaaaa");
    auto changedText = makeDiamondGraph("aaaaabaa");
    // The edge from 4 to 6 spans the changed character at position 5.
    checkMerge(original, changedText, 4);
    auto changedStart = makeDiamondGraph("baaaabaa");
    checkMerge(original, changedStart, 0);
}

void testEmptyAndSelfMerge() {
    SegmentGraph graph;
    auto appended = makeDiamondGraph("aa");
    checkMerge(graph, appended, 0);
    SegmentGraph empty;
    checkMerge(graph, empty, 0);

    const auto *start = &graph.start();
    bool callbackCalled = false;
    graph.merge(graph, [&](const auto &) { callbackCalled = true; });
    FCITX_ASSERT(!callbackCalled);
    FCITX_ASSERT(&graph.start() == start);
    FCITX_ASSERT(graph.checkGraph());
}

void testFirstNextAndPrev() {
    SegmentGraph empty;
    FCITX_ASSERT(empty.getNode(0) == &empty.start());
    FCITX_ASSERT(empty.start().firstNext() == nullptr);
    FCITX_ASSERT(empty.start().firstPrev() == nullptr);

    auto graph = makeDiamondGraph("aa");
    FCITX_ASSERT(graph.getNode(0) == &graph.start());
    FCITX_ASSERT(graph.getNode(1) == &graph.node(1));
    FCITX_ASSERT(graph.getNode(2) == &graph.end());
    FCITX_ASSERT(graph.start().firstPrev() == nullptr);
    FCITX_ASSERT(graph.start().firstNext() == &graph.node(2));
    FCITX_ASSERT(graph.node(1).firstPrev() == &graph.start());
    FCITX_ASSERT(graph.node(1).firstNext() == &graph.end());
    FCITX_ASSERT(graph.end().firstNext() == nullptr);
    FCITX_ASSERT(graph.end().firstPrev() == &graph.start());

    auto unbranched = makeDiamondGraph("aa", 0);
    FCITX_ASSERT(unbranched.getNode(1) == nullptr);
}

} // namespace

int main() {
    testConvergingPaths();
    testEarliestDifference();
    testChangedEdgesAndText();
    testEmptyAndSelfMerge();
    testFirstNextAndPrev();
    return 0;
}
