/*
 * SPDX-FileCopyrightText: 2017-2017 CSSlayer <wengxt@gmail.com>
 *
 * SPDX-License-Identifier: LGPL-2.1-or-later
 */
#include "pinyincontext.h"
#include <algorithm>
#include <cassert>
#include <cstddef>
#include <functional>
#include <iterator>
#include <limits>
#include <list>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <tuple>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <variant>
#include <vector>
#include <boost/container_hash/hash.hpp>
#include <fcitx-utils/charutils.h>
#include <fcitx-utils/inputbuffer.h>
#include <fcitx-utils/keysym.h>
#include <fcitx-utils/macros.h>
#include <fcitx-utils/signals.h>
#include <fcitx-utils/stringutils.h>
#include <fcitx-utils/utf8.h>
#include "libime/core/historybigram.h"
#include "libime/core/inputbuffer.h"
#include "libime/core/languagemodel.h"
#include "libime/core/lattice.h"
#include "libime/core/segmentgraph.h"
#include "libime/core/userlanguagemodel.h"
#include "libime/pinyin/constants.h"
#include "pinyindecoder.h"
#include "pinyindecoder_p.h"
#include "pinyinencoder.h"
#include "pinyinencoder_p.h"
#include "pinyinime.h"
#include "pinyinmatchstate.h"
#include "pinyinmatchstate_p.h"
#include "pinyinpreedit.h"
#include "pinyinpreedit_p.h"

namespace libime {

namespace {
enum class LearnWordResult {
    Normal,  /// word is consisted all from regular word from dict.
    Custom,  /// word is consisted with custom word (e.g. symbol replacement).
    Ignored, /// not learned as word.
};

enum class SelectedPinyinType {
    Normal,
    Custom,
    Separator,
};

// Get encoded full pinyin.
std::string sentenceEncodedFullPinyin(const SentenceResult &candidate) {
    std::string pinyin;
    size_t length = 0;
    for (const auto &node : candidate.sentence()) {
        if (!node->as<PinyinLatticeNode>().encodedPinyin().empty()) {
            length += node->as<PinyinLatticeNode>().encodedPinyin().size();
        }
    }
    pinyin.reserve(length);
    for (const auto &node : candidate.sentence()) {
        if (!node->as<PinyinLatticeNode>().encodedPinyin().empty()) {
            pinyin += node->as<PinyinLatticeNode>().encodedPinyin();
        }
    }
    return pinyin;
}

size_t candidateSelectTo(const SentenceResult &candidate) {
    return candidate.sentence().empty()
               ? 0
               : candidate.sentence().back()->to()->index();
}

struct SelectedPinyin {
    SelectedPinyin(size_t s, PinyinWordNode word, SelectedPinyinType type)
        : offset_(s), word_(std::move(word)), type_(type) {}

    const std::string &encodedPinyin() const { return word_.encodedPinyin(); }

    size_t offset_;
    PinyinWordNode word_;
    SelectedPinyinType type_;
};

struct CandidateDedupByPinyin {
    std::string text_;
    std::string fullPinyin_;

    bool operator==(const CandidateDedupByPinyin &other) const {
        return text_ == other.text_ && fullPinyin_ == other.fullPinyin_;
    }
};

struct CandidateDedupByPinyinHash {
    size_t operator()(const CandidateDedupByPinyin &key) const {
        size_t seed = std::hash<std::string>()(key.text_);
        boost::hash_combine(seed, std::hash<std::string>()(key.fullPinyin_));
        return seed;
    }
};

CandidateDedupByPinyin candidateDedupByPinyin(const SentenceResult &candidate) {
    return {.text_ = candidate.toString(),
            .fullPinyin_ = sentenceEncodedFullPinyin(candidate)};
}

struct CandidateDedupBySelectRange {
    std::string text_;
    std::string end_;

    bool operator==(const CandidateDedupBySelectRange &other) const {
        return text_ == other.text_ && end_ == other.end_;
    }
};

struct CandidateDedupBySelectRangeHash {
    size_t operator()(const CandidateDedupBySelectRange &key) const {
        size_t seed = std::hash<std::string>()(key.text_);
        boost::hash_combine(seed, std::hash<std::string>()(key.end_));
        return seed;
    }
};

CandidateDedupBySelectRange
candidateDedupBySelectRange(const SentenceResult &candidate) {
    return {.text_ = candidate.toString(),
            .end_ = std::to_string(candidateSelectTo(candidate))};
}

bool hasCorrection(const SentenceResult &candidate) {
    return std::ranges::any_of(
        candidate.sentence(), [](const LatticeNode *node) {
            return node->as<PinyinLatticeNode>().isCorrection();
        });
}

} // namespace

class PinyinContextPrivate : public fcitx::QPtrHolder<PinyinContext> {
public:
    struct PinyinPin {
        size_t start;
        size_t end;
        PinyinSyllable syllable;
    };

    using SelectionStep = std::vector<SelectedPinyin>;
    using ContextAction = std::variant<SelectionStep, PinyinPin>;

    PinyinContextPrivate(PinyinContext *q, PinyinIME *ime)
        : QPtrHolder(q), ime_(ime), matchState_(q) {}

    struct DynamicKeyEntry {
        // 0 = deterministic static char, >= dynamicTokenBase = dynamic token.
        uint16_t token = 0;
        std::vector<PinyinKeyCandidate> candidates;
    };

    std::vector<ContextAction> actions_;
    std::vector<DynamicKeyEntry> dynamicKeyEntries_;
    uint16_t nextDynamicKeyToken_ = PinyinMatchStatePrivate::dynamicTokenBase;

    bool sp_ = false;
    int maxSentenceLength_ = -1;
    PinyinIME *ime_;
    SegmentGraph segs_;
    Lattice lattice_;
    PinyinMatchState matchState_;
    std::vector<SentenceResult> candidates_;
    std::unordered_set<std::string> candidatesSet_;
    mutable bool candidatesToCursorNeedUpdate_ = true;
    mutable std::vector<SentenceResult> candidatesToCursor_;
    mutable std::unordered_set<std::string> candidatesToCursorSet_;
    std::vector<fcitx::ScopedConnection> conn_;
    std::list<PinyinWordNode> contextWords_;

    size_t selectedLength() const {
        for (auto iter = actions_.rbegin(); iter != actions_.rend(); ++iter) {
            if (const auto *sel = std::get_if<SelectionStep>(&*iter)) {
                if (!sel->empty()) {
                    return sel->back().offset_;
                }
            }
        }
        return 0;
    }

    size_t pinnedEnd() const {
        const size_t selLen = selectedLength();
        for (auto iter = actions_.rbegin(); iter != actions_.rend(); ++iter) {
            if (const auto *pin = std::get_if<PinyinPin>(&*iter)) {
                if (pin->start >= selLen) {
                    return pin->end;
                }
            }
        }
        return selLen;
    }

    size_t nextPinStart() const {
        FCITX_Q();
        size_t pos = pinnedEnd();
        const auto &input = q->userInput();
        while (pos < input.size() && input[pos] == '\'') {
            ++pos;
        }
        return pos;
    }

    std::vector<PinyinPin> activePins(size_t baseOffset) const {
        std::vector<PinyinPin> pins;
        for (const auto &action : actions_) {
            if (const auto *pin = std::get_if<PinyinPin>(&action)) {
                if (pin->start >= baseOffset) {
                    pins.push_back(*pin);
                }
            }
        }
        return pins;
    }

    std::optional<PinyinSyllable> findActivePin(size_t graphStart,
                                                size_t graphEnd) const {
        if (actions_.empty()) {
            return std::nullopt;
        }
        const size_t baseOffset = selectedLength();
        const size_t start = baseOffset + graphStart;
        const size_t end = baseOffset + graphEnd;
        for (const auto &action : actions_) {
            if (const auto *pin = std::get_if<PinyinPin>(&action)) {
                if (pin->start < baseOffset) {
                    continue;
                }
                if (pin->start == start) {
                    return pin->end == end ? std::optional(pin->syllable)
                                           : std::nullopt;
                }
                if (pin->start > start) {
                    break;
                }
            }
        }
        return std::nullopt;
    }

    uint16_t allocateDynamicKeyToken() {
        if (nextDynamicKeyToken_ < PinyinMatchStatePrivate::dynamicTokenBase) {
            clearDecodeState(/*clearMatchCache=*/true);
            nextDynamicKeyToken_ = PinyinMatchStatePrivate::dynamicTokenBase;
            for (auto &entry : dynamicKeyEntries_) {
                if (!entry.candidates.empty()) {
                    entry.token = nextDynamicKeyToken_++;
                }
            }
        }
        return nextDynamicKeyToken_++;
    }

    bool hasDynamicKeyFrom(size_t start) const {
        for (size_t i = start; i < dynamicKeyEntries_.size(); ++i) {
            if (!dynamicKeyEntries_[i].candidates.empty()) {
                return true;
            }
        }
        return false;
    }

    uint16_t dynamicKeyTokenAt(size_t graphIndex) const {
        const size_t absIndex = selectedLength() + graphIndex;
        if (absIndex < dynamicKeyEntries_.size()) {
            return dynamicKeyEntries_[absIndex].token;
        }
        return 0;
    }

    NormalizedKeyInput keyInputAt(size_t absIndex) const {
        FCITX_Q();
        const char ch = q->userInput()[absIndex];
        const float scale = ime_->correctionPenaltyScale();
        if (absIndex < dynamicKeyEntries_.size() &&
            !dynamicKeyEntries_[absIndex].candidates.empty()) {
            return NormalizedKeyInput(
                ch, dynamicKeyEntries_[absIndex].candidates, scale);
        }
        if (ime_->fuzzyFlags().test(PinyinFuzzyFlag::Correction) &&
            ime_->correctionProfile()) {
            return buildNormalizedKeyInput(ch, ime_->correctionProfile().get(),
                                           scale);
        }
        return NormalizedKeyInput(ch, {}, scale);
    }

    std::vector<NormalizedKeyInput> keyInputsForAbsRange(size_t absStart,
                                                         size_t absEnd) const {
        FCITX_Q();
        const size_t clampedEnd = std::min(absEnd, q->userInput().size());
        std::vector<NormalizedKeyInput> result;
        if (absStart >= clampedEnd) {
            return result;
        }
        result.reserve(clampedEnd - absStart);
        for (size_t i = absStart; i < clampedEnd; ++i) {
            result.push_back(keyInputAt(i));
        }
        return result;
    }

    std::vector<NormalizedKeyInput>
    keyInputsForGraphRange(size_t graphStart, size_t graphEnd,
                           std::string_view segment) const {
        FCITX_Q();
        const size_t baseOffset = selectedLength();
        const size_t absStart = baseOffset + graphStart;
        const size_t absEnd = baseOffset + graphEnd;
        const auto &input = q->userInput();
        if (absEnd <= input.size() &&
            std::string_view(input).substr(absStart, absEnd - absStart) ==
                segment) {
            return keyInputsForAbsRange(absStart, absEnd);
        }
        const auto *profile =
            ime_->fuzzyFlags().test(PinyinFuzzyFlag::Correction)
                ? ime_->correctionProfile().get()
                : nullptr;
        return buildNormalizedKeyInputs(segment, profile,
                                        ime_->correctionPenaltyScale());
    }

    bool exceedsMaxSentenceLength() const {
        if (maxSentenceLength_ <= 0 || candidates_.empty()) {
            return false;
        }
        int sz = 0;
        for (const auto &s : candidates_[0].sentence()) {
            auto segLength = s->path().size();
            sz += static_cast<int>(
                std::max(static_cast<decltype(segLength)>(1), segLength) - 1);
        }
        return sz > maxSentenceLength_;
    }

    bool cancelTill(size_t pos) {
        auto it = std::remove_if(
            actions_.begin(), actions_.end(),
            [pos](const ContextAction &action) {
                if (const auto *sel = std::get_if<SelectionStep>(&action)) {
                    return !sel->empty() && sel->back().offset_ > pos;
                }
                const auto &pin = std::get<PinyinPin>(action);
                return pin.end > pos;
            });
        if (it == actions_.end()) {
            return false;
        }
        clearDecodeState();
        actions_.erase(it, actions_.end());
        return true;
    }

    size_t alignCursorToNextSegment() const {
        FCITX_Q();
        auto currentCursor = q->cursor();
        auto start = q->selectedLength();
        if (currentCursor < start) {
            return start;
        }
        while (!segs_.getNode(currentCursor - start) &&
               currentCursor < q->size()) {
            currentCursor += 1;
        }
        return currentCursor;
    }

    bool needCandidatesToCursor() const {
        FCITX_Q();
        if (q->cursor() == q->selectedLength()) {
            return false;
        }

        return alignCursorToNextSegment() != q->size();
    }

    void clearCandidates() {
        candidates_.clear();
        candidatesToCursor_.clear();
        candidatesToCursorNeedUpdate_ = false;
        candidatesSet_.clear();
        candidatesToCursorSet_.clear();
    }

    void clearDecodeState(bool clearMatchCache = false) {
        // Cached lattice states embed pointers to contextWords_ and selected_
        // elements, and both are part of the start state of decoding.
        // Preserve token-keyed dictionary LRU caches in matchState_ unless a
        // full reset is requested.
        clearCandidates();
        lattice_.clear();
        if (clearMatchCache) {
            matchState_.clear();
            if (dynamicKeyEntries_.empty()) {
                nextDynamicKeyToken_ =
                    PinyinMatchStatePrivate::dynamicTokenBase;
            }
            segs_ = SegmentGraph();
        } else if (segs_.size() > 0) {
            SegmentGraph emptyGraph;
            segs_.merge(
                emptyGraph,
                [this](
                    const std::unordered_set<const SegmentGraphNode *> &nodes) {
                    matchState_.discardNode(nodes);
                });
        }
    }

    PinyinWordNode makeContextWordNode(const std::string &word) const {
        return {{word, ""}, ime_->model()->index(word)};
    }

    PinyinWordNode
    makeContextWordNode(const HistoryBigram::WordWithCode &word) const {
        return {word, ime_->model()->index(word.first)};
    }

    template <typename T>
    void updateContextWords(std::span<const T> words, bool clear) {
        if (words.empty() && (!clear || contextWords_.empty())) {
            return;
        }
        if (clear) {
            contextWords_.clear();
        }
        const size_t needed = LanguageModel::maxOrder() - 1;
        for (const auto &word : words.last(std::min(words.size(), needed))) {
            contextWords_.push_back(makeContextWordNode(word));
        }
        while (contextWords_.size() > needed) {
            contextWords_.pop_front();
        }
        clearDecodeState();
        FCITX_Q();
        q->update();
    }

    void updateCandidatesToCursor() const {
        FCITX_Q();
        if (!candidatesToCursorNeedUpdate_) {
            return;
        }
        candidatesToCursorNeedUpdate_ = false;
        candidatesToCursor_.clear();
        candidatesToCursorSet_.clear();

        std::unordered_map<CandidateDedupByPinyin, size_t,
                           CandidateDedupByPinyinHash>
            duplicateByPinyin;
        auto insertCandidate = [this,
                                &duplicateByPinyin](SentenceResult candidate) {
            auto byPinyin = candidateDedupByPinyin(candidate);
            auto byPinyinIter = duplicateByPinyin.find(byPinyin);
            if (byPinyinIter != duplicateByPinyin.end()) {
                auto &oldCandidate = candidatesToCursor_[byPinyinIter->second];
                if (std::make_tuple(candidateSelectTo(candidate),
                                    candidate.score()) >
                    std::make_tuple(candidateSelectTo(oldCandidate),
                                    oldCandidate.score())) {
                    oldCandidate = std::move(candidate);
                }
                return;
            }

            candidatesToCursor_.push_back(std::move(candidate));
            duplicateByPinyin.emplace(byPinyin, candidatesToCursor_.size() - 1);
            candidatesToCursorSet_.insert(std::move(byPinyin.text_));
        };

        auto start = q->selectedLength();
        auto currentCursor = alignCursorToNextSegment();
        // Poke best sentence from lattice, ignore nbest option for now.
        auto nodeRange = lattice_.nodes(&segs_.node(currentCursor - start));
        if (!nodeRange.empty()) {
            insertCandidate(nodeRange.front().toSentenceResult());
        }
        for (const auto &candidate : candidates_) {
            const auto &sentence = candidate.sentence();
            if (sentence.size() == 1) {
                if (candidateSelectTo(candidate) + start > currentCursor) {
                    continue;
                }
                insertCandidate(candidate);
            } else if (sentence.size() > 1) {
                auto newSentence = sentence;
                while (!newSentence.empty() &&
                       newSentence.back()->to()->index() + start >
                           currentCursor) {
                    newSentence.pop_back();
                }
                if (!newSentence.empty()) {
                    const auto score = newSentence.back()->score();
                    SentenceResult partial(std::move(newSentence), score);
                    insertCandidate(std::move(partial));
                }
            }
        }

        std::unordered_set<CandidateDedupBySelectRange,
                           CandidateDedupBySelectRangeHash>
            duplicateByRange;
        std::erase_if(
            candidatesToCursor_,
            [&duplicateByRange](const SentenceResult &candidate) {
                if (duplicateByRange
                        .insert(candidateDedupBySelectRange(candidate))
                        .second) {
                    return false;
                }
                return hasCorrection(candidate);
            });
    }

    template <typename FillSentence>
    void selectHelper(const FillSentence &fillSentence) {
        FCITX_Q();
        auto &selection = std::get<SelectionStep>(
            actions_.emplace_back(std::in_place_type<SelectionStep>));
        fillSentence(selection);
        // add some special code for handling separator at the end
        auto remain =
            std::string_view(q->userInput()).substr(q->selectedLength());
        if (!remain.empty()) {
            if (std::all_of(remain.begin(), remain.end(),
                            [](char c) { return c == '\''; })) {
                selection.emplace_back(q->size(), PinyinWordNode({}, 0),
                                       SelectedPinyinType::Separator);
            }
        }

        // Changing selected_ changes the start state of remaining segments even
        // if they share a prefix with previous unselected input.
        clearDecodeState();
        q->update();
    }

    void select(const SentenceResult &sentence) {
        FCITX_Q();
        auto offset = q->selectedLength();
        selectHelper([offset, &sentence,
                      this](std::vector<SelectedPinyin> &selection) {
            for (const auto &p : sentence.sentence()) {
                selection.emplace_back(
                    offset + p->to()->index(),
                    PinyinWordNode{
                        {p->word(), p->as<PinyinLatticeNode>().encodedPinyin()},
                        ime_->model()->index(p->word())},

                    SelectedPinyinType::Normal);
            }
        });
    }

    void selectCustom(size_t inputLength, std::string_view segment,
                      std::string_view encodedPinyin) {
        FCITX_Q();
        auto offset = q->selectedLength();
        selectHelper([this, offset, &segment, inputLength,
                      &encodedPinyin](std::vector<SelectedPinyin> &selection) {
            auto index = ime_->model()->index(segment);
            selection.emplace_back(
                offset + inputLength,
                PinyinWordNode{{segment, encodedPinyin}, index},
                SelectedPinyinType::Custom);
        });
    }

    std::tuple<LearnWordResult, std::string> learnWord() {
        std::string ss;
        std::string pinyin;
        size_t selectionCount = 0;
        const SelectionStep *firstSelection = nullptr;
        for (const auto &action : actions_) {
            if (const auto *s = std::get_if<SelectionStep>(&action)) {
                if (!firstSelection) {
                    firstSelection = s;
                }
                ++selectionCount;
            }
        }
        if (selectionCount == 0) {
            return {LearnWordResult::Ignored, ""};
        }
        // don't learn existing word.
        if (selectionCount == 1 && firstSelection->size() == 1) {
            return {LearnWordResult::Ignored, ""};
        }
        // Validate the learning word.
        // All single || custom || length <= 4
        bool hasCustom = false;
        size_t totalPinyinLength = 0;
        bool isAllSingleWord = true;
        for (const auto &action : actions_) {
            const auto *s = std::get_if<SelectionStep>(&action);
            if (!s) {
                continue;
            }
            isAllSingleWord =
                isAllSingleWord &&
                (s->empty() ||
                 (s->size() == 1 &&
                  ((*s)[0].type_ == SelectedPinyinType::Separator ||
                   (*s)[0].encodedPinyin().size() == 2)));
            for (const auto &item : *s) {
                if (item.type_ == SelectedPinyinType::Separator) {
                    continue;
                }
                if (item.type_ == SelectedPinyinType::Custom) {
                    hasCustom = true;
                }
                // We can't learn non pinyin word.
                if (item.encodedPinyin().empty() ||
                    item.encodedPinyin().size() % 2 != 0) {
                    return {LearnWordResult::Ignored, ""};
                }
                totalPinyinLength += item.encodedPinyin().size() / 2;
            }
        }

        FCITX_Q();
        if (!hasCustom) {
            if ((!isAllSingleWord && totalPinyinLength > 4)) {
                return {LearnWordResult::Ignored, ""};
            }
            if (ime_->model()->containsNonUnigram(q->selectedWords())) {
                return {LearnWordResult::Ignored, ""};
            }
        }

        for (const auto &action : actions_) {
            const auto *s = std::get_if<SelectionStep>(&action);
            if (!s) {
                continue;
            }
            for (const auto &item : *s) {
                if (item.type_ == SelectedPinyinType::Separator) {
                    continue;
                }
                assert(!item.encodedPinyin().empty());
                assert(item.encodedPinyin().size() % 2 == 0);
                ss += item.word_.word();
                if (!pinyin.empty()) {
                    pinyin.push_back('\'');
                }
                pinyin += PinyinEncoder::decodeFullPinyin(item.encodedPinyin());
            }
        }

        if (auto opt = ime_->dict()->lookupWord(PinyinDictionary::UserDict,
                                                pinyin, ss)) {
            return {LearnWordResult::Ignored, ""};
        }

        ime_->dict()->addWord(PinyinDictionary::UserDict, pinyin, ss,
                              hasCustom ? -1 : 0);

        auto encodedPinyin = PinyinEncoder::encodeFullPinyinWithFlags(
            pinyin, PinyinFuzzyFlag::VE_UE);

        return {hasCustom ? LearnWordResult::Custom : LearnWordResult::Normal,
                std::string(encodedPinyin.data(), encodedPinyin.size())};
    }

    PinyinPreeditPrivate buildPreedit(PinyinPreeditMode mode,
                                      bool buildSegments) const;
};

void matchPinyinCase(std::string_view ref, std::string &actualPinyin) {
    if (ref.size() != fcitx::utf8::length(actualPinyin)) {
        return;
    }

    auto iter = fcitx::utf8::MakeUTF8CharIterator(actualPinyin.begin(),
                                                  actualPinyin.end());
    for (size_t i = 0; i < ref.size(); ++i, ++iter) {
        if (fcitx::charutils::isupper(ref[i])) {
            auto charRange = iter.charRange();
            if (iter.charLength() == 1 &&
                fcitx::charutils::islower(iter.view()[0])) {
                *charRange.first = fcitx::charutils::toupper(*charRange.first);
            } else if (*iter == 0x00fc) {
                *charRange.first = 0xc3;
                *std::next(charRange.first) = 0x9c;
            }
        }
    }
}

std::optional<PinyinSyllable>
PinyinMatchStatePrivate::findPinnedSyllable(const PinyinContext *context,
                                            size_t start, size_t end) {
    if (!context) {
        return std::nullopt;
    }
    return context->d_func()->findActivePin(start, end);
}

uint16_t PinyinMatchStatePrivate::dynamicKeyToken(const PinyinContext *context,
                                                  size_t index) {
    if (!context) {
        return 0;
    }
    return context->d_func()->dynamicKeyTokenAt(index);
}

std::vector<NormalizedKeyInput>
PinyinMatchStatePrivate::keyInputsForRange(const PinyinContext *context,
                                           size_t start, size_t end,
                                           std::string_view segment) {
    if (!context) {
        return {};
    }
    return context->d_func()->keyInputsForGraphRange(start, end, segment);
}

PinyinContext::PinyinContext(PinyinIME *ime)
    : InputBuffer(fcitx::InputBufferOption::AsciiOnly),
      d_ptr(std::make_unique<PinyinContextPrivate>(this, ime)) {
    FCITX_D();
    d->conn_.emplace_back(
        ime->connect<PinyinIME::optionChanged>([this]() { clear(); }));
    d->conn_.emplace_back(
        ime->dict()->connect<PinyinDictionary::dictionaryChanged>(
            [this](size_t) {
                FCITX_D();
                d->clearDecodeState(/*clearMatchCache=*/true);
                if (!empty() && !selected()) {
                    update();
                }
            }));
}

PinyinContext::~PinyinContext() {}

void PinyinContext::setUseShuangpin(bool sp) {
    FCITX_D();
    if (d->sp_ == sp) {
        return;
    }
    d->sp_ = sp;
    d->clearDecodeState(/*clearMatchCache=*/true);
    if (!empty() && !selected()) {
        update();
    }
}

bool PinyinContext::useShuangpin() const {
    FCITX_D();
    return d->sp_;
}

void PinyinContext::setMaxSentenceLength(int length) {
    FCITX_D();
    d->maxSentenceLength_ = length;
    d->clearDecodeState(/*clearMatchCache=*/true);
    if (!empty() && !selected()) {
        update();
    }
}

int PinyinContext::maxSentenceLength() const {
    FCITX_D();
    return d->maxSentenceLength_;
}

bool PinyinContext::type(char primary,
                         std::span<const PinyinKeyCandidate> candidates) {
    FCITX_D();
    if (d->exceedsMaxSentenceLength()) {
        return false;
    }
    auto changed = d->cancelTill(cursor());
    const size_t oldCursor = cursor();
    const size_t oldSize = size();
    const bool inserted = InputBuffer::typeImpl(&primary, 1);
    changed = inserted || changed;
    if (size() > oldSize) {
        PinyinContextPrivate::DynamicKeyEntry slot;
        if (!candidates.empty()) {
            slot.token = d->allocateDynamicKeyToken();
            slot.candidates.assign(candidates.begin(), candidates.end());
        }
        d->dynamicKeyEntries_.insert(d->dynamicKeyEntries_.begin() +
                                         static_cast<ptrdiff_t>(oldCursor),
                                     std::move(slot));
        // SegmentGraph::merge() compares only characters and edge topology, not
        // per-key dynamic weights, so mid-buffer edits shifting/covering
        // dynamic keys must rebuild segs_/lattice_/matchedPaths_.
        if (oldCursor < oldSize && d->hasDynamicKeyFrom(oldCursor)) {
            d->clearDecodeState(/*clearMatchCache=*/false);
        }
    }
    assert(d->dynamicKeyEntries_.size() == size());
    if (changed) {
        update();
    }
    return changed;
}

bool PinyinContext::typeImpl(const char *s, size_t length) {
    FCITX_D();
    if (d->exceedsMaxSentenceLength()) {
        return false;
    }
    auto changed = d->cancelTill(cursor());
    const size_t oldCursor = cursor();
    const size_t oldSize = size();
    changed = InputBuffer::typeImpl(s, length) || changed;
    if (size() > oldSize) {
        const size_t inserted = size() - oldSize;
        d->dynamicKeyEntries_.insert(d->dynamicKeyEntries_.begin() +
                                         static_cast<ptrdiff_t>(oldCursor),
                                     inserted, {});
        if (oldCursor < oldSize && d->hasDynamicKeyFrom(oldCursor)) {
            d->clearDecodeState(/*clearMatchCache=*/false);
        }
    }
    assert(d->dynamicKeyEntries_.size() == size());
    if (changed) {
        update();
    }
    return changed;
}

void PinyinContext::erase(size_t from, size_t to) {
    if (from >= to || to > size()) {
        return;
    }

    FCITX_D();
    const size_t oldSize = size();
    // check if erase everything
    if (from == 0 && to == oldSize) {
        d->dynamicKeyEntries_.clear();
        d->clearDecodeState(/*clearMatchCache=*/true);
        d->actions_.clear();
    } else {
        const bool needRebuildDecodeState =
            to < oldSize && d->hasDynamicKeyFrom(from);
        d->cancelTill(from);
        d->dynamicKeyEntries_.erase(
            d->dynamicKeyEntries_.begin() + static_cast<ptrdiff_t>(from),
            d->dynamicKeyEntries_.begin() + static_cast<ptrdiff_t>(to));
        if (needRebuildDecodeState) {
            d->clearDecodeState(/*clearMatchCache=*/false);
        }
    }
    InputBuffer::erase(from, to);
    assert(d->dynamicKeyEntries_.size() == size());

    if (!empty()) {
        update();
    }
}

void PinyinContext::setCursor(size_t pos) {
    FCITX_D();
    auto oldCursor = cursor();
    auto cancelled = d->cancelTill(pos);
    InputBuffer::setCursor(pos);
    if (cancelled) {
        update();
    } else {
        if (cursor() != oldCursor) {
            d->candidatesToCursorNeedUpdate_ = true;
        }
    }
}

int PinyinContext::pinyinBeforeCursor() const {
    FCITX_D();
    auto len = selectedLength();
    auto c = cursor();
    if (c < len) {
        return -1;
    }
    c -= len;
    if (!d->candidates_.empty()) {
        for (const auto &s : d->candidates_[0].sentence()) {
            for (auto iter = s->path().begin(),
                      end = std::prev(s->path().end());
                 iter < end; iter++) {
                auto from = (*iter)->index();
                auto to = (*std::next(iter))->index();
                if (to >= c) {
                    return from + len;
                }
            }
        }
    }
    return -1;
}

int PinyinContext::pinyinAfterCursor() const {
    FCITX_D();
    auto len = selectedLength();
    auto c = cursor();
    if (c < len) {
        return -1;
    }
    c -= len;
    if (!d->candidates_.empty()) {
        for (const auto &s : d->candidates_[0].sentence()) {
            for (auto iter = s->path().begin(),
                      end = std::prev(s->path().end());
                 iter < end; iter++) {
                auto to = (*std::next(iter))->index();
                if (to > c) {
                    return to + len;
                }
            }
        }
    }
    return -1;
}

const std::vector<SentenceResult> &PinyinContext::candidates() const {
    FCITX_D();
    return d->candidates_;
}

const std::unordered_set<std::string> &PinyinContext::candidateSet() const {
    FCITX_D();
    return d->candidatesSet_;
}

const std::vector<SentenceResult> &PinyinContext::candidatesToCursor() const {
    FCITX_D();
    if (!d->needCandidatesToCursor()) {
        return d->candidates_;
    }
    d->updateCandidatesToCursor();
    return d->candidatesToCursor_;
}

const std::unordered_set<std::string> &
PinyinContext::candidatesToCursorSet() const {
    FCITX_D();
    if (!d->needCandidatesToCursor()) {
        return d->candidatesSet_;
    }
    d->updateCandidatesToCursor();
    return d->candidatesToCursorSet_;
}

void PinyinContext::select(size_t idx) {
    FCITX_D();
    const auto &candidates = this->candidates();
    assert(idx < candidates.size());
    d->select(candidates[idx]);
}

void PinyinContext::selectCandidatesToCursor(size_t idx) {
    FCITX_D();
    const auto &candidates = this->candidatesToCursor();
    assert(idx < candidates.size());
    d->select(candidates[idx]);
}

void PinyinContext::selectCustom(size_t inputLength, std::string_view segment,
                                 std::string_view encodedPinyin) {
    FCITX_D();
    if (inputLength == 0 && selectedLength() + inputLength > size()) {
        throw std::out_of_range("Invalid input length");
    }
    if (encodedPinyin.size() % 2 != 0) {
        throw std::invalid_argument("Invalid encoded pinyin");
    }
    d->selectCustom(inputLength, segment, encodedPinyin);
}

bool PinyinContext::cancelTill(size_t pos) {
    FCITX_D();
    if (d->cancelTill(pos)) {
        update();
        return true;
    }
    return false;
}

void PinyinContext::cancel() {
    FCITX_D();
    if (!d->actions_.empty()) {
        // There is no point to reuse any existing matching state.
        // For example, cancel from (tao zi) tao zi to  tao zi tao zi.
        // Even if they share the same prefix, the start state won't be same.
        d->clearDecodeState();
        d->actions_.pop_back();
    }
    update();
}

bool PinyinContext::canCancel() const {
    FCITX_D();
    return !d->actions_.empty();
}

size_t PinyinContext::pinnedEnd() const {
    FCITX_D();
    return d->pinnedEnd();
}

bool PinyinContext::pinPinyin(size_t inputLength, PinyinSyllable syllable) {
    FCITX_D();
    const size_t start = d->nextPinStart();
    if (inputLength == 0 || inputLength > size() - start) {
        return false;
    }
    const size_t end = start + inputLength;
    if (syllable.initial() == PinyinInitial::Invalid ||
        (syllable.initial() == PinyinInitial::Zero &&
         syllable.final() == PinyinFinal::Invalid)) {
        return false;
    }
    if (syllable.final() != PinyinFinal::Invalid &&
        !PinyinEncoder::isValidInitialFinal(syllable.initial(),
                                            syllable.final())) {
        return false;
    }
    const auto segment =
        std::string_view(userInput()).substr(start, inputLength);
    if (segment.find('\'') != std::string_view::npos) {
        return false;
    }
    d->clearDecodeState();
    d->actions_.emplace_back(
        PinyinContextPrivate::PinyinPin{start, end, syllable});
    update();
    return true;
}

std::vector<std::pair<size_t, PinyinSyllable>>
PinyinContext::candidatePinyins() const {
    FCITX_D();
    if (empty() || selected()) {
        return {};
    }
    const size_t selLen = selectedLength();
    const size_t start = d->nextPinStart();
    if (start >= size()) {
        return {};
    }
    const auto *startNode = d->segs_.getNode(start - selLen);
    if (!startNode) {
        return {};
    }

    const auto flags = d->ime_->fuzzyFlags();
    const auto spProfile = d->matchState_.shuangpinProfile();
    const auto distancePenalty =
        d->ime_->model()->unknownPenalty() / PINYIN_DISTANCE_PENALTY_FACTOR;

    struct CandidatePinyinInfo {
        bool hasScore = false;
        float score = -std::numeric_limits<float>::max();
        bool inGraph = false;
        bool isCorrection = false;
        float correctionCost = 0.0F;
        size_t fuzzyWeight = 0;
        bool isBareInitial = false;
        size_t inputLength = 0;
        PinyinSyllable syllable{PinyinInitial::Invalid, PinyinFinal::Invalid};
    };

    auto fuzzyWeightOf = [](PinyinFuzzyFlags f) -> size_t {
        size_t weight = 0;
        if (f.test(PinyinFuzzyFlag::Correction)) {
            f = f.unset(PinyinFuzzyFlag::Correction);
            weight += PINYIN_CORRECTION_FUZZY_FACTOR;
        }
        if (f.test(PinyinFuzzyFlag::AdvancedTypo)) {
            f = f.unset(PinyinFuzzyFlag::AdvancedTypo);
            weight += PINYIN_ADVACNED_TYPO_FUZZY_FACTOR;
        }
        if (f != PinyinFuzzyFlag::None) {
            weight += 1;
        }
        return weight;
    };

    const SegmentGraphNode *sepFrom = nullptr;
    if (startNode->prevSize() == 1) {
        const auto *prev = startNode->firstPrev();
        if (d->segs_.segment(*prev, *startNode).starts_with("'")) {
            sepFrom = prev;
        }
    }

    std::map<PinyinSyllable, CandidatePinyinInfo> dedup;
    auto addSegment =
        [&](size_t absStart, size_t inputLength, bool inGraph,
            const std::map<PinyinSyllable, float> *bestExactScore,
            const std::map<PinyinInitial, float> *bestInitialScore) {
            const auto keys =
                d->keyInputsForAbsRange(absStart, absStart + inputLength);
            const auto syls =
                spProfile ? shuangpinToWeightedSyllables(keys, *spProfile,
                                                         flags, !inGraph)
                          : stringToWeightedSyllables(keys, flags, !inGraph);
            for (const auto &[initial, finals] : syls) {
                if (initial == PinyinInitial::Invalid) {
                    continue;
                }
                for (const auto &[final, weighted] : finals) {
                    if (initial == PinyinInitial::Zero &&
                        final == PinyinFinal::Invalid) {
                        continue;
                    }
                    const PinyinSyllable syl(initial, final);
                    CandidatePinyinInfo info;
                    info.inGraph = inGraph;
                    info.isCorrection = weighted.isCorrection;
                    info.correctionCost = weighted.correctionCost;
                    info.fuzzyWeight = fuzzyWeightOf(weighted.flags);
                    info.isBareInitial = (final == PinyinFinal::Invalid);
                    info.inputLength = inputLength;
                    info.syllable = syl;
                    if (info.isBareInitial) {
                        if (bestInitialScore) {
                            if (auto iter = bestInitialScore->find(initial);
                                iter != bestInitialScore->end()) {
                                info.hasScore = true;
                                info.score = iter->second;
                            }
                        }
                    } else if (bestExactScore) {
                        if (auto iter = bestExactScore->find(syl);
                            iter != bestExactScore->end()) {
                            info.hasScore = true;
                            info.score = iter->second;
                        }
                    }

                    if (auto [iter, inserted] = dedup.emplace(syl, info);
                        !inserted) {
                        const bool better =
                            info.fuzzyWeight != iter->second.fuzzyWeight
                                ? info.fuzzyWeight < iter->second.fuzzyWeight
                                : std::make_tuple(info.inGraph,
                                                  info.correctionCost,
                                                  info.hasScore, info.score,
                                                  info.inputLength) >
                                      std::make_tuple(
                                          iter->second.inGraph,
                                          iter->second.correctionCost,
                                          iter->second.hasScore,
                                          iter->second.score,
                                          iter->second.inputLength);
                        if (better) {
                            iter->second = info;
                        }
                    }
                }
            }
        };

    const size_t maxPrefixLen =
        std::min<size_t>(spProfile ? 2 : 6, size() - start);
    uint8_t seenLengths = 0;

    for (const auto &nextNode : startNode->nexts()) {
        const auto segment = d->segs_.segment(*startNode, nextNode);
        if (segment.empty() || segment.starts_with("'")) {
            continue;
        }
        const size_t inputLength = nextNode.index() - startNode->index();
        if (inputLength <= maxPrefixLen) {
            seenLengths |= static_cast<uint8_t>(1U << inputLength);
        }
        const float adjust =
            static_cast<float>(d->segs_.distanceToEnd(nextNode)) *
            distancePenalty;

        std::map<PinyinSyllable, float> bestExactScore;
        std::map<PinyinInitial, float> bestInitialScore;
        for (const auto &latticeNode : d->lattice_.nodes(&nextNode)) {
            const bool matchesStart =
                latticeNode.from() == startNode ||
                (sepFrom && latticeNode.from() == sepFrom &&
                 latticeNode.path().size() == 3 &&
                 latticeNode.path()[1] == startNode);
            if (!matchesStart) {
                continue;
            }
            const auto &encoded =
                static_cast<const PinyinLatticeNode &>(latticeNode)
                    .encodedPinyin();
            if (encoded.size() != 2) {
                continue;
            }
            const auto nodeInit = static_cast<PinyinInitial>(encoded[0]);
            const auto nodeFin = static_cast<PinyinFinal>(encoded[1]);
            const float score = latticeNode.score() + adjust;
            const PinyinSyllable nodeSyl(nodeInit, nodeFin);
            if (auto [iter, inserted] = bestExactScore.emplace(nodeSyl, score);
                !inserted && score > iter->second) {
                iter->second = score;
            }
            if (auto [iter, inserted] =
                    bestInitialScore.emplace(nodeInit, score);
                !inserted && score > iter->second) {
                iter->second = score;
            }
        }

        addSegment(start, inputLength, /*inGraph=*/true, &bestExactScore,
                   &bestInitialScore);
    }

    const auto remaining = std::string_view(userInput()).substr(start);
    const size_t extraCorrectionMaxLen = spProfile ? 1U : 2U;
    for (size_t len = 1; len <= maxPrefixLen; ++len) {
        if (remaining[len - 1] == '\'') {
            break;
        }
        const bool needsExtraCorrection =
            flags.test(PinyinFuzzyFlag::Correction) &&
            len <= extraCorrectionMaxLen;
        if ((seenLengths & static_cast<uint8_t>(1U << len)) &&
            !needsExtraCorrection) {
            continue;
        }
        addSegment(start, len, /*inGraph=*/false, nullptr, nullptr);
    }

    std::vector<CandidatePinyinInfo> sorted;
    sorted.reserve(dedup.size());
    for (const auto &[key, info] : dedup) {
        sorted.push_back(info);
    }
    std::sort(
        sorted.begin(), sorted.end(),
        [](const CandidatePinyinInfo &lhs, const CandidatePinyinInfo &rhs) {
            if (lhs.inGraph != rhs.inGraph) {
                return lhs.inGraph > rhs.inGraph;
            }
            if (lhs.isCorrection != rhs.isCorrection) {
                return !lhs.isCorrection;
            }
            if (lhs.hasScore != rhs.hasScore) {
                return lhs.hasScore > rhs.hasScore;
            }
            if (lhs.hasScore && lhs.score != rhs.score) {
                return lhs.score > rhs.score;
            }
            if (lhs.correctionCost != rhs.correctionCost) {
                return lhs.correctionCost > rhs.correctionCost;
            }
            if (lhs.fuzzyWeight != rhs.fuzzyWeight) {
                return lhs.fuzzyWeight < rhs.fuzzyWeight;
            }
            if (lhs.isBareInitial != rhs.isBareInitial) {
                return !lhs.isBareInitial;
            }
            if (lhs.inputLength != rhs.inputLength) {
                return lhs.inputLength > rhs.inputLength;
            }
            return lhs.syllable < rhs.syllable;
        });

    std::vector<std::pair<size_t, PinyinSyllable>> result;
    result.reserve(sorted.size());
    for (const auto &info : sorted) {
        result.emplace_back(info.inputLength, info.syllable);
    }
    return result;
}

State PinyinContext::state() const {
    FCITX_D();
    auto *model = d->ime_->model();
    State state = model->nullState();
    for (const auto &word : d->contextWords_) {
        if (word.word().empty()) {
            continue;
        }
        State temp;
        model->score(state, word, temp);
        state = std::move(temp);
    }
    for (const auto &action : d->actions_) {
        const auto *s =
            std::get_if<PinyinContextPrivate::SelectionStep>(&action);
        if (!s) {
            continue;
        }
        for (const auto &item : *s) {
            if (item.word_.word().empty()) {
                continue;
            }
            State temp;
            model->score(state, item.word_, temp);
            state = std::move(temp);
        }
    }
    return state;
}

void PinyinContext::update() {
    FCITX_D();
    if (empty()) {
        clear();
        return;
    }

    if (selected()) {
        d->clearCandidates();
    } else {
        const size_t start = selectedLength();
        State state = this->state();

        auto activePins = d->activePins(start);

        auto parseGap = [this, d](size_t absStart, size_t len) -> SegmentGraph {
            std::string gap = userInput().substr(absStart, len);
            auto keys = d->keyInputsForAbsRange(absStart, absStart + len);
            if (auto spProfile = d->matchState_.shuangpinProfile()) {
                return parseUserShuangpinWeighted(
                    std::move(gap), keys, *spProfile, d->ime_->fuzzyFlags(),
                    d->ime_->partialSpMinLength());
            }
            return parseUserPinyinWeighted(std::move(gap), keys,
                                           d->ime_->fuzzyFlags());
        };

        SegmentGraph newGraph;
        if (activePins.empty()) {
            newGraph = parseGap(start, userInput().size() - start);
        } else {
            std::string remaining = userInput().substr(start);
            newGraph = SegmentGraph(remaining);
            auto copySubGraph = [&newGraph](size_t baseOffset,
                                            const SegmentGraph &sub) {
                for (size_t i = 0; i < sub.size(); ++i) {
                    const auto *node = sub.getNode(i);
                    if (!node) {
                        continue;
                    }
                    for (const auto &next : node->nexts()) {
                        newGraph.addNext(baseOffset + i,
                                         baseOffset + next.index());
                    }
                }
            };
            size_t pos = 0;
            for (const auto &pin : activePins) {
                const size_t pinStart = pin.start - start;
                const size_t pinEnd = pin.end - start;
                if (pos < pinStart) {
                    copySubGraph(pos, parseGap(start + pos, pinStart - pos));
                }
                newGraph.addNext(pinStart, pinEnd);
                pos = pinEnd;
            }
            if (pos < remaining.size()) {
                copySubGraph(pos,
                             parseGap(start + pos, remaining.size() - pos));
            }
        }
        d->segs_.merge(
            newGraph,
            [d](const std::unordered_set<const SegmentGraphNode *> &nodes) {
                d->lattice_.discardNode(nodes);
                d->matchState_.discardNode(nodes);
            });
        auto &graph = d->segs_;

        d->ime_->decoder()->decode(d->lattice_, d->segs_, d->ime_->nbest(),
                                   state, d->ime_->maxDistance(),
                                   d->ime_->minPath(), d->ime_->beamSize(),
                                   d->ime_->frameSize(), &d->matchState_);

        d->clearCandidates();

        // Add n-best result.
        for (size_t i = 0, e = d->lattice_.sentenceSize(); i < e; i++) {
            d->candidates_.push_back(d->lattice_.sentence(i));
        }

        const auto *bos = &graph.start();

        auto beginSize = d->candidates_.size();
        const auto distancePenalty =
            d->ime_->model()->unknownPenalty() / PINYIN_DISTANCE_PENALTY_FACTOR;
        std::vector<size_t> distances(graph.size() + 1, 0);
        for (size_t i = graph.size(); i > 0; i--) {
            const auto *graphNode = graph.getNode(i);
            if (!graphNode) {
                continue;
            }
            if (i < graph.size()) {
                const auto *next = graphNode->firstNext();
                assert(next);
                const auto nextIndex = next->index();
                assert(nextIndex > i && nextIndex <= graph.size());
                distances[i] = distances[nextIndex] + 1;
            }
            const auto adjust =
                static_cast<float>(distances[i]) * distancePenalty;

            float min = 0;
            float max = -std::numeric_limits<float>::max();

            // Enumerate over all the lattice node, if from == bos, this is
            // a dictionary word match.
            // Add all words that does not contain pinyin correction.
            for (const auto &latticeNode : d->lattice_.nodes(graphNode)) {
                if (latticeNode.from() == bos &&
                    !static_cast<const PinyinLatticeNode &>(latticeNode)
                         .isCorrection()) {
                    if (!d->ime_->model()->isNodeUnknown(latticeNode)) {
                        min = std::min(latticeNode.score(), min);
                        max = std::max(latticeNode.score(), max);
                    }
                    d->candidates_.push_back(
                        latticeNode.toSentenceResult(adjust));
                }
            }

            // Filter correction word based on score
            for (const auto &latticeNode : d->lattice_.nodes(graphNode)) {
                if (latticeNode.from() == bos &&
                    static_cast<const PinyinLatticeNode &>(latticeNode)
                        .isCorrection()) {
                    if ((latticeNode.score() > min &&
                         latticeNode.score() + d->ime_->maxDistance() > max) ||
                        static_cast<const PinyinLatticeNode &>(latticeNode)
                                .encodedPinyin()
                                .size() <= 2) {
                        d->candidates_.push_back(
                            latticeNode.toSentenceResult(adjust));
                    }
                }
            }

            // This part is the phrase that's constructable from lattice.
            for (const auto &latticeNode : d->lattice_.nodes(graphNode)) {
                if (latticeNode.from() != bos && latticeNode.score() > min &&
                    latticeNode.score() + d->ime_->maxDistance() > max &&
                    !static_cast<const PinyinLatticeNode &>(latticeNode)
                         .anyCorrectionOnPath()) {
                    d->candidates_.push_back(
                        latticeNode.toSentenceResult(adjust));
                }
            }
        }
        std::sort(d->candidates_.begin() + beginSize, d->candidates_.end(),
                  std::greater<>());
        {
            size_t index = 0;
            size_t count = 0;
            const auto limit = d->ime_->wordCandidateLimit();
            std::unordered_set<CandidateDedupByPinyin,
                               CandidateDedupByPinyinHash>
                duplicateByPinyin;
            std::unordered_set<CandidateDedupBySelectRange,
                               CandidateDedupBySelectRangeHash>
                duplicateByRange;
            auto &candidatesSet = d->candidatesSet_;
            candidatesSet.clear();
            std::erase_if(
                d->candidates_,
                [&candidatesSet, &duplicateByPinyin, &duplicateByRange, &index,
                 &count, beginSize, limit](const SentenceResult &candidate) {
                    bool beforeBeginSize = index++ < beginSize;
                    auto byPinyin = candidateDedupByPinyin(candidate);
                    if (duplicateByPinyin.contains(byPinyin)) {
                        return true;
                    }
                    auto byRange = candidateDedupBySelectRange(candidate);
                    if (duplicateByRange.contains(byRange) &&
                        hasCorrection(candidate)) {
                        return true;
                    }

                    if (!beforeBeginSize && limit) {
                        const bool isSinglePinyinWord =
                            candidate.sentence().size() == 1 &&
                            candidate.sentence()
                                    .front()
                                    ->as<PinyinLatticeNode>()
                                    .encodedPinyin()
                                    .size() == 2;
                        if (!isSinglePinyinWord) {
                            if (count >= limit) {
                                return true;
                            }
                            count++;
                        }
                    }

                    candidatesSet.insert(byPinyin.text_);
                    duplicateByPinyin.insert(std::move(byPinyin));
                    duplicateByRange.insert(std::move(byRange));
                    return false;
                });
        }

        d->candidatesToCursorNeedUpdate_ = true;
    }

    const size_t minCursor = d->pinnedEnd();
    if (cursor() < minCursor) {
        setCursor(minCursor);
    }
}

bool PinyinContext::selected() const {
    if (userInput().empty()) {
        return false;
    }

    return selectedLength() == size();
}

std::string PinyinContext::selectedSentence() const {
    FCITX_D();
    std::string ss;
    for (const auto &action : d->actions_) {
        const auto *s =
            std::get_if<PinyinContextPrivate::SelectionStep>(&action);
        if (!s) {
            continue;
        }
        for (const auto &item : *s) {
            ss += item.word_.word();
        }
    }
    return ss;
}

size_t PinyinContext::selectedLength() const {
    FCITX_D();
    return d->selectedLength();
}

std::string PinyinContext::preedit() const {
    return preedit(ime()->preeditMode());
}

std::pair<std::string, size_t> PinyinContext::preeditWithCursor() const {
    return preeditWithCursor(ime()->preeditMode());
}

std::string PinyinContext::preedit(PinyinPreeditMode mode) const {
    return preeditWithCursor(mode).first;
}

PinyinPreeditPrivate
PinyinContextPrivate::buildPreedit(PinyinPreeditMode mode,
                                   bool buildSegments) const {
    FCITX_Q();
    std::string ss;
    std::vector<PinyinPreeditPrivate::Segment> segments;
    size_t prevSelectedOffset = 0;
    for (const auto &action : actions_) {
        const auto *s = std::get_if<SelectionStep>(&action);
        if (!s) {
            continue;
        }
        for (const auto &item : *s) {
            const size_t startPivot = ss.size();
            ss += item.word_.word();
            if (buildSegments && ss.size() > startPivot) {
                segments.push_back({
                    .textStart = startPivot,
                    .textEnd = ss.size(),
                    .rawStart = prevSelectedOffset,
                    .rawEnd = item.offset_,
                    .type = PinyinPreeditPrivate::Segment::Type::Selected,
                });
            }
            prevSelectedOffset = item.offset_;
        }
    }

    const auto len = q->selectedLength();
    auto c = q->cursor();
    size_t actualCursor = ss.size();
    // should not happen
    c = std::max(c, len);

    auto resultSize = ss.size();
    bool hasPinned = false;
    size_t pinnedRangeStart = 0;
    size_t pinnedRangeEnd = 0;

    if (!candidates_.empty()) {
        bool first = true;
        for (const auto &node : candidates_[0].sentence()) {
            for (auto iter = node->path().begin(),
                      end = std::prev(node->path().end());
                 iter < end; iter++) {
                if (!first) {
                    ss += " ";
                    resultSize += 1;
                } else {
                    first = false;
                }
                auto from = (*iter)->index();
                auto to = (*std::next(iter))->index();
                const size_t rawFrom = from + len;
                const size_t rawTo = to + len;
                const size_t rawLen = to - from;
                size_t cursorInPinyin = c - rawFrom;
                const size_t startPivot = resultSize;
                auto pinyin = segs_.segment(from, to);
                const auto pinned = findActivePin(from, to);
                std::string actualPinyin;
                PinyinInitial displayInitial = PinyinInitial::Invalid;
                if (mode == PinyinPreeditMode::Pinyin) {
                    if (pinned) {
                        displayInitial = pinned->initial();
                        actualPinyin =
                            PinyinEncoder::initialFinalToPinyinString(
                                pinned->initial(), pinned->final());
                        if (!q->useShuangpin()) {
                            matchPinyinCase(pinyin, actualPinyin);
                        }
                    } else {
                        // The reason that we don't use fuzzy flag from option
                        // is that we'd like to keep the preedit as is.
                        // Otherwise, "qign" would be displayed as "qing", which
                        // would be confusing to user about what is actually
                        // being typed.
                        auto segKeys = keyInputsForGraphRange(from, to, pinyin);
                        MatchedWeightedPinyinSyllables syls =
                            q->useShuangpin()
                                ? shuangpinToWeightedSyllables(
                                      segKeys, *ime_->shuangpinProfile(),
                                      PinyinFuzzyFlag::None)
                                : stringToWeightedSyllables(
                                      segKeys, PinyinFuzzyFlag::None);
                        if (!syls.empty() && !syls.front().second.empty()) {
                            std::string_view candidatePinyin =
                                node->as<PinyinLatticeNode>().encodedPinyin();
                            auto nthPinyin =
                                std::distance(node->path().begin(), iter);
                            PinyinInitial bestInitial = syls[0].first;
                            PinyinFinal bestFinal = syls[0].second[0].first;

                            // Try to match the candidate syllables from all
                            // possible none-fuzzy possible syls.
                            if (static_cast<size_t>((nthPinyin * 2) + 2) <=
                                candidatePinyin.size()) {
                                auto candidateInitial =
                                    static_cast<PinyinInitial>(
                                        candidatePinyin[nthPinyin * 2]);
                                auto candidateFinal = static_cast<PinyinFinal>(
                                    candidatePinyin[(nthPinyin * 2) + 1]);

                                bool found = false;
                                for (const auto &initial : syls) {
                                    for (const auto &[final, weighted] :
                                         initial.second) {
                                        if (weighted.flags !=
                                                PinyinFuzzyFlag::None ||
                                            weighted.isCorrection) {
                                            continue;
                                        }
                                        if (candidateInitial == initial.first &&
                                            (final == PinyinFinal::Invalid ||
                                             candidateFinal == final)) {
                                            bestInitial = initial.first;
                                            bestFinal = final;
                                            found = true;
                                            break;
                                        }
                                    }
                                    if (found) {
                                        break;
                                    }
                                }
                            }

                            displayInitial = bestInitial;
                            actualPinyin =
                                PinyinEncoder::initialFinalToPinyinString(
                                    bestInitial, bestFinal);
                            if (!q->useShuangpin()) {
                                matchPinyinCase(pinyin, actualPinyin);
                            }
                        }
                    }
                }
                if (!actualPinyin.empty()) {
                    if (c > rawFrom && c <= rawTo) {
                        if (c == rawTo) {
                            cursorInPinyin = actualPinyin.size();
                        } else if (q->useShuangpin()) {
                            switch (cursorInPinyin) {
                            case 0:
                                break;
                            case 1:
                                if (pinyin.size() == 2 &&
                                    displayInitial == PinyinInitial::Zero) {
                                    actualPinyin = fcitx::stringutils::concat(
                                        "_", actualPinyin);
                                }
                                // Zero case, we just append one.
                                if (displayInitial != PinyinInitial::Zero) {
                                    cursorInPinyin =
                                        PinyinEncoder::initialToString(
                                            displayInitial)
                                            .size();
                                }
                                break;
                            default:
                                cursorInPinyin = actualPinyin.size();
                                break;
                            }
                        } else {
                            cursorInPinyin =
                                std::min(fcitx::utf8::length(actualPinyin),
                                         cursorInPinyin);
                            cursorInPinyin = fcitx::utf8::ncharByteLength(
                                actualPinyin.begin(), cursorInPinyin);
                        }
                    }
                    ss.append(actualPinyin);
                    resultSize += actualPinyin.size();
                    if (buildSegments) {
                        using SegType = PinyinPreeditPrivate::Segment::Type;
                        uint8_t splitOffset = 0;
                        if (q->useShuangpin()) {
                            if (rawLen >= 2) {
                                const size_t split =
                                    displayInitial != PinyinInitial::Zero
                                        ? std::min(
                                              PinyinEncoder::initialToString(
                                                  displayInitial)
                                                  .size(),
                                              actualPinyin.size())
                                        : std::min<size_t>(1,
                                                           actualPinyin.size());
                                splitOffset = static_cast<uint8_t>(split);
                            } else {
                                splitOffset =
                                    static_cast<uint8_t>(actualPinyin.size());
                            }
                        }
                        segments.push_back({
                            .textStart = startPivot,
                            .textEnd = resultSize,
                            .rawStart = rawFrom,
                            .rawEnd = rawTo,
                            .splitOffset = splitOffset,
                            .type = q->useShuangpin() ? SegType::Shuangpin
                                                      : SegType::Pinyin,
                        });
                    }
                } else {
                    ss.append(pinyin.data(), pinyin.size());
                    resultSize += pinyin.size();
                    if (buildSegments && resultSize > startPivot) {
                        segments.push_back({
                            .textStart = startPivot,
                            .textEnd = resultSize,
                            .rawStart = rawFrom,
                            .rawEnd = rawTo,
                            .type = PinyinPreeditPrivate::Segment::Type::Raw,
                        });
                    }
                }
                if (pinned) {
                    if (!hasPinned) {
                        pinnedRangeStart = startPivot;
                        hasPinned = true;
                    }
                    pinnedRangeEnd = resultSize;
                }
                if (c > rawFrom && c <= rawTo) {
                    actualCursor = startPivot + cursorInPinyin;
                }
            }
        }
    }
    if (c == q->size()) {
        actualCursor = resultSize;
    }
    return {
        .text_ = std::move(ss),
        .cursor_ = actualCursor,
        .userInputSize_ = q->size(),
        .pinnedRange_ = hasPinned
                            ? std::make_pair(pinnedRangeStart, pinnedRangeEnd)
                            : std::pair<size_t, size_t>{0, 0},
        .segments_ = std::move(segments),
    };
}

std::pair<std::string, size_t>
PinyinContext::preeditWithCursor(PinyinPreeditMode mode) const {
    FCITX_D();
    auto info = d->buildPreedit(mode, /*buildSegments=*/false);
    return {std::move(info.text_), info.cursor_};
}

PinyinPreedit
PinyinContext::preeditInfo(std::optional<PinyinPreeditMode> mode) const {
    FCITX_D();
    PinyinPreedit result;
    *result.d_func() = d->buildPreedit(mode.value_or(ime()->preeditMode()),
                                       /*buildSegments=*/true);
    return result;
}

std::vector<std::string> PinyinContext::selectedWords() const {
    FCITX_D();
    std::vector<std::string> newSentence;
    for (const auto &action : d->actions_) {
        const auto *s =
            std::get_if<PinyinContextPrivate::SelectionStep>(&action);
        if (!s) {
            continue;
        }
        for (const auto &item : *s) {
            if (item.type_ != SelectedPinyinType::Separator) {
                newSentence.push_back(item.word_.word());
            }
        }
    }
    return newSentence;
}

std::vector<HistoryBigram::WordWithCode>
PinyinContext::selectedWordsWithPinyin() const {
    FCITX_D();
    std::vector<HistoryBigram::WordWithCode> newSentence;
    for (const auto &action : d->actions_) {
        const auto *s =
            std::get_if<PinyinContextPrivate::SelectionStep>(&action);
        if (!s) {
            continue;
        }
        for (const auto &item : *s) {
            if (item.type_ != SelectedPinyinType::Separator) {
                newSentence.emplace_back(item.word_.word(),
                                         item.encodedPinyin());
            }
        }
    }
    return newSentence;
}

std::string PinyinContext::selectedFullPinyin() const {
    FCITX_D();
    std::string pinyin;
    for (const auto &action : d->actions_) {
        const auto *s =
            std::get_if<PinyinContextPrivate::SelectionStep>(&action);
        if (!s) {
            continue;
        }
        for (const auto &item : *s) {
            if (!item.encodedPinyin().empty()) {
                if (!pinyin.empty()) {
                    pinyin.push_back('\'');
                }
                pinyin += PinyinEncoder::decodeFullPinyin(item.encodedPinyin());
            }
        }
    }
    return pinyin;
}

std::string PinyinContext::candidateFullPinyin(size_t idx) const {
    FCITX_D();
    return candidateFullPinyin(d->candidates_[idx]);
}

std::string
PinyinContext::candidateFullPinyin(const SentenceResult &candidate) const {
    std::string pinyin;
    for (const auto &node : candidate.sentence()) {
        if (!node->as<PinyinLatticeNode>().encodedPinyin().empty()) {
            if (!pinyin.empty()) {
                pinyin.push_back('\'');
            }
            pinyin += PinyinEncoder::decodeFullPinyin(
                node->as<PinyinLatticeNode>().encodedPinyin());
        }
    }
    return pinyin;
}

void PinyinContext::learn() {
    FCITX_D();
    if (!selected()) {
        return;
    }

    std::vector<HistoryBigram::WordWithCode> newSentence;
    if (auto [result, encodedWordPinyin] = d->learnWord();
        result != LearnWordResult::Ignored) {
        // Do not insert custom to history for the first time.
        if (result == LearnWordResult::Normal) {
            // Create new sentence with the whole new learned word.
            newSentence.push_back({sentence(), encodedWordPinyin});
        } else {
            return;
        }
    } else {
        newSentence = selectedWordsWithPinyin();
    }

    if (std::ranges::any_of(newSentence, [](const auto &word) {
            return word.second.empty();
        })) {
        // Don't add to history if there is any non-pinyin word.
        return;
    }

    auto context = contextWordsWithPinyin();
    d->ime_->model()->history().addWithContext(contextWordsWithPinyin(),
                                               std::move(newSentence));
}

void PinyinContext::setContextWords(
    const std::vector<std::string> &contextWords) {
    FCITX_D();
    d->updateContextWords(std::span{contextWords}, /*clear=*/true);
}

void PinyinContext::clearContextWords() {
    FCITX_D();
    d->updateContextWords(std::span<const std::string>{}, /*clear=*/true);
}

void PinyinContext::appendContextWords(
    const std::vector<std::string> &contextWords) {
    FCITX_D();
    d->updateContextWords(std::span{contextWords}, /*clear=*/false);
}

std::vector<std::string> PinyinContext::contextWords() const {
    FCITX_D();
    std::vector<std::string> words;
    words.reserve(d->contextWords_.size());
    for (const auto &word : d->contextWords_) {
        words.push_back(word.word());
    }
    return words;
}

void PinyinContext::setContextWordsWithPinyin(
    const std::vector<HistoryBigram::WordWithCode> &contextWordsWithPinyin) {
    FCITX_D();
    d->updateContextWords(std::span{contextWordsWithPinyin}, /*clear=*/true);
}

void PinyinContext::appendContextWordsWithPinyin(
    const std::vector<HistoryBigram::WordWithCode> &contextWordsWithPinyin) {
    FCITX_D();
    d->updateContextWords(std::span{contextWordsWithPinyin}, /*clear=*/false);
}

std::vector<HistoryBigram::WordWithCode>
PinyinContext::contextWordsWithPinyin() const {
    FCITX_D();
    std::vector<HistoryBigram::WordWithCode> words;
    words.reserve(d->contextWords_.size());
    for (const auto &word : d->contextWords_) {
        words.push_back({word.word(), word.encodedPinyin()});
    }
    return words;
}

bool PinyinContext::learnWord() { return false; }

PinyinIME *PinyinContext::ime() const {
    FCITX_D();
    return d->ime_;
}
} // namespace libime
