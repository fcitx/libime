/*
 * SPDX-FileCopyrightText: 2017-2017 CSSlayer <wengxt@gmail.com>
 *
 * SPDX-License-Identifier: LGPL-2.1-or-later
 */
#ifndef _FCITX_LIBIME_PINYIN_PINYINCONTEXT_H_
#define _FCITX_LIBIME_PINYIN_PINYINCONTEXT_H_

#include <cstddef>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_set>
#include <utility>
#include <vector>
#include <fcitx-utils/macros.h>
#include <libime/core/inputbuffer.h>
#include <libime/core/languagemodel.h>
#include <libime/core/lattice.h>
#include <libime/pinyin/libimepinyin_export.h>
#include <libime/pinyin/pinyinencoder.h>
#include <libime/pinyin/pinyinpreedit.h>
#include "libime/core/historybigram.h"

namespace libime {
class PinyinIME;
class PinyinContextPrivate;
class PinyinMatchStatePrivate;
enum class PinyinPreeditMode;

class LIBIMEPINYIN_EXPORT PinyinContext : public InputBuffer {
    friend class PinyinMatchStatePrivate;

public:
    PinyinContext(PinyinIME *ime);
    virtual ~PinyinContext();

    void setUseShuangpin(bool sp);
    bool useShuangpin() const;

    using InputBuffer::type;

    /**
     * Type a single character accompanied by per-key weighted candidate letters
     * (positive linear weights/likelihoods).
     */
    bool type(char primary, std::span<const PinyinKeyCandidate> candidates);

    void erase(size_t from, size_t to) override;
    void setCursor(size_t pos) override;

    int maxSentenceLength() const;
    void setMaxSentenceLength(int length);

    const std::vector<SentenceResult> &candidates() const;

    /**
     * Return the set of candidates, useful for deduplication.
     *
     * @see PinyinContext::candidates
     * @since 1.0.18
     */
    const std::unordered_set<std::string> &candidateSet() const;

    const std::vector<SentenceResult> &candidatesToCursor() const;

    /**
     * Return the set of candidates to current cursor.
     *
     * @see PinyinContext::candidatesToCursor
     * @since 1.0.18
     */
    const std::unordered_set<std::string> &candidatesToCursorSet() const;
    void select(size_t idx);
    void selectCandidatesToCursor(size_t idx);
    void cancel();
    bool cancelTill(size_t pos);

    /**
     * Whether cancel() has any selection or pinned pinyin to undo.
     */
    bool canCancel() const;

    /**
     * End offset in userInput() of the selected and active pinned prefix.
     *
     * Always satisfies selectedLength() <= pinnedEnd() <= cursor() <= size().
     * Equal to selectedLength() when there are no active pins in the
     * unselected part.
     *
     * @since 1.1.19
     */
    size_t pinnedEnd() const;

    /**
     * Pin the next inputLength bytes starting after the current selected and
     * pinned prefix to a specific syllable.
     *
     * Requires inputLength > 0, pinnedEnd + inputLength <= size(), no separator
     * inside the range, and a valid syllable.
     */
    bool pinPinyin(size_t inputLength, PinyinSyllable syllable);

    /**
     * Return candidate (inputLength, syllable) pairs starting after the current
     * selected and pinned prefix, ordered by lattice score.
     */
    std::vector<std::pair<size_t, PinyinSyllable>> candidatePinyins() const;

    /**
     * Create a custom selection
     *
     * This allows Engine to do make a custom selection that is not pinyin.
     *
     * @param inputLength the length of characters to match in the input
     * @param segment segment
     * @param encodedPinyin whether this segment has a pinyin
     * @since 1.1.7
     */
    void selectCustom(size_t inputLength, std::string_view segment,
                      std::string_view encodedPinyin = "");

    /// Whether the input is fully selected.
    bool selected() const;

    /// The sentence for this context, can be used as preedit.
    std::string sentence() const {
        const auto &c = candidates();
        if (!c.empty()) {
            return selectedSentence() + c[0].toString();
        }
        return selectedSentence();
    }

    std::string preedit(PinyinPreeditMode mode) const;

    /// Mixed preedit (selected hanzi + pinyin).
    std::pair<std::string, size_t>
    preeditWithCursor(PinyinPreeditMode mode) const;

    std::string preedit() const;

    /// Mixed preedit (selected hanzi + pinyin).
    std::pair<std::string, size_t> preeditWithCursor() const;

    /**
     * Mixed preedit (selected hanzi + pinyin) with cursor and pinned range.
     *
     * @param mode preedit mode override; defaults to ime()->preeditMode() when
     * std::nullopt.
     * @since 1.1.19
     */
    PinyinPreedit
    preeditInfo(std::optional<PinyinPreeditMode> mode = std::nullopt) const;

    /// Selected hanzi.
    std::string selectedSentence() const;

    /// Selected pinyin length.
    size_t selectedLength() const;

    /// Selected hanzi segments.
    std::vector<std::string> selectedWords() const;

    /// Selected hanzi with encoded pinyin
    std::vector<HistoryBigram::WordWithCode> selectedWordsWithPinyin() const;

    /// Get the full pinyin string of the selected part.
    std::string selectedFullPinyin() const;

    /// Get the full pinyin string of certain candidate.
    std::string candidateFullPinyin(size_t i) const;

    /// Get the full pinyin string of certain candidate.
    std::string candidateFullPinyin(const SentenceResult &candidate) const;

    /// Add the selected part to history if selected() == true.
    void learn();

    /// Return the position of last pinyin. E.g. 你h|ao, return the offset
    /// before h.
    int pinyinBeforeCursor() const;

    /// Return the position of last pinyin. E.g. 你h|ao, return the offset after
    /// h.
    int pinyinAfterCursor() const;

    PinyinIME *ime() const;

    /**
     * Opaque language model state for the current context and selection.
     *
     * Note: The returned State may reference internal nodes of this
     * PinyinContext and becomes invalid when context words, selection, or the
     * input buffer are modified or cleared.
     */
    State state() const;

    /**
     * Set context words for better prediction.
     * @param contextWords The context words.
     * @since 1.1.13
     */
    void setContextWords(const std::vector<std::string> &contextWords);

    /**
     * Clear context words.
     * @since 1.1.13
     */
    void clearContextWords();

    /**
     * Append context words for better prediction.
     * @param contextWords The context words.
     * @since 1.1.13
     */
    void appendContextWords(const std::vector<std::string> &contextWords);

    /**
     * Get context words for better prediction.
     * @return current context words
     * @since 1.1.13
     */
    std::vector<std::string> contextWords() const;

    /**
     * Set context words with pinyin for better prediction.
     * @param contextWordsWithPinyin The context words with encoded pinyin.
     * @since 1.1.14
     */
    void setContextWordsWithPinyin(
        const std::vector<HistoryBigram::WordWithCode> &contextWordsWithPinyin);

    /**
     * Append context words with pinyin for better prediction.
     * @param contextWordsWithPinyin The context words with pinyin.
     * @since 1.1.14
     */
    void appendContextWordsWithPinyin(
        const std::vector<HistoryBigram::WordWithCode> &contextWordsWithPinyin);

    /**
     * Get context words with pinyin for better prediction.
     * @return current context words with pinyin
     * @since 1.1.14
     */
    std::vector<HistoryBigram::WordWithCode> contextWordsWithPinyin() const;

protected:
    bool typeImpl(const char *s, size_t length) override;

private:
    void update();
    bool learnWord();
    std::unique_ptr<PinyinContextPrivate> d_ptr;
    FCITX_DECLARE_PRIVATE(PinyinContext);
};
} // namespace libime

#endif // _FCITX_LIBIME_PINYIN_PINYINCONTEXT_H_
