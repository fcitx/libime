/*
 * SPDX-FileCopyrightText: 2026-2026 CSSlayer <wengxt@gmail.com>
 *
 * SPDX-License-Identifier: LGPL-2.1-or-later
 */

#include <cmath>
#include <list>
#include <string>
#include <string_view>
#include <vector>
#include <fcitx-utils/log.h>
#include "libime/core/historybigram.h"
#include "libime/core/languagemodel.h"
#include "libime/core/lattice.h"
#include "libime/core/userlanguagemodel.h"
#include "testdir.h"

using namespace libime;

int main() {
    UserLanguageModel model(LIBIME_BINARY_DIR "/data/sc.lm");
    model.history().add({"你", "希望"});
    model.setCodeExtractor(
        [](const WordNode *node) -> std::string { return node->word(); });

    // wordsScore with multiple words must not hold dangling WordNode pointers
    // across internal vector reallocations.
    std::vector<std::string_view> words;
    words.reserve(64);
    for (int i = 0; i < 64; ++i) {
        words.emplace_back(i % 2 == 0 ? "你" : "希望");
    }
    const State initState = model.nullState();
    const float ws = model.wordsScore(initState, words);
    float expected = 0.0F;
    State refState = initState;
    State refOut;
    std::list<WordNode> refNodes;
    for (const auto w : words) {
        refNodes.emplace_back(w, model.index(w));
        expected += model.score(refState, refNodes.back(), refOut);
        refState = refOut;
    }
    FCITX_ASSERT(std::abs(ws - expected) < 1e-3F) << ws << " != " << expected;

    return 0;
}
