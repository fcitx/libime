/*
 * SPDX-FileCopyrightText: 2017-2017 CSSlayer <wengxt@gmail.com>
 *
 * SPDX-License-Identifier: LGPL-2.1-or-later
 */

#include "segmentgraph.h"
#include <algorithm>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <queue>
#include <unordered_set>
#include <utility>
#include <vector>
#include <boost/range/combine.hpp>
#include <boost/tuple/tuple.hpp>

namespace libime {

struct SegmentGraphNodeGreater {
    bool operator()(const SegmentGraphNode *lhs,
                    const SegmentGraphNode *rhs) const {
        return lhs->index() > rhs->index();
    }
};

bool SegmentGraphBase::bfs(const SegmentGraphNode *from,
                           const SegmentGraphBFSCallback &callback) const {
    std::priority_queue<const SegmentGraphNode *,
                        std::vector<const SegmentGraphNode *>,
                        SegmentGraphNodeGreater>
        q;
    std::unordered_set<const SegmentGraphNode *> visited{from};
    q.push(from);
    while (!q.empty()) {
        const auto *node = q.top();
        q.pop();

        if (!callback(*this, node)) {
            return false;
        }
        for (const auto &next : node->nexts()) {
            if (visited.insert(&next).second) {
                q.push(&next);
            }
        }
    }
    return true;
}

size_t SegmentGraph::check(const SegmentGraph &graph) const {
    const size_t minSize = std::min(size(), graph.size());
    std::vector<uint8_t> reachable(minSize + 1, 0);
    reachable[0] = 1;
    for (size_t i = 0; i <= minSize; ++i) {
        if (!reachable[i]) {
            continue;
        }
        const auto *old = graph_[i].get();
        const auto *now = graph.graph_[i].get();
        assert(old && now);
        assert(old->index() == now->index());
        if (old->nextSize() != now->nextSize()) {
            return i;
        }

        for (auto t : boost::combine(old->childs(), now->childs())) {
            const auto *nold = &SegmentGraphNode::castConst(boost::get<0>(t));
            const auto *nnow = &SegmentGraphNode::castConst(boost::get<1>(t));
            if (nold->index() != nnow->index() ||
                segment(*old, *nold) != graph.segment(*now, *nnow)) {
                return i;
            }
            assert(nold->index() > i && nold->index() <= minSize);
            reachable[nold->index()] = 1;
        }
    }

    return end().index() + 1;
}

void SegmentGraph::merge(SegmentGraph &graph,
                         const DiscardCallback &discardCallback) {
    if (&graph == this) {
        return;
    }
    auto since = check(graph);
    std::unordered_set<const SegmentGraphNode *> nodeToDiscard;
    for (size_t i = 0; i < since; i++) {
        if (auto *node = graph_[i].get()) {
            std::vector<SegmentGraphNode *> newNext;
            newNext.reserve(node->nextSize());
            for (auto *ele : node->childs()) {
                auto &next = SegmentGraphNode::cast(ele);
                SegmentGraphNode *n;
                if (next.index() >= since) {
                    n = graph.graph_[next.index()].get();
                } else {
                    n = &next;
                }
                newNext.push_back(n);
            }
            node->removeAllChild();
            for (auto *n : newNext) {
                node->addEdge(*n);
            }
        }
        graph.graph_[i].reset();
    }

    mutableData() = graph.data();

    // these nodes will be discarded by resize()
    if (data().size() + 1 < graph_.size()) {
        for (size_t i = data().size() + 1; i < graph_.size(); i++) {
            if (const auto *node = graph_[i].get()) {
                nodeToDiscard.insert(node);
            }
        }
    }

    resize(data().size() + 1);
    for (size_t i = since; i <= size(); i++) {
        if (const auto *node = graph_[i].get()) {
            nodeToDiscard.insert(node);
        }
        std::swap(graph_[i], graph.graph_[i]);
        graph.graph_[i].reset();
    }

    if (discardCallback) {
        discardCallback(nodeToDiscard);
    }
}
} // namespace libime
