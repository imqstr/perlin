#include "client/ui/TextEdit.hpp"

#include "client/systems/bindings/Keys.hpp"
#include "util/Utf8.hpp"

#include <algorithm>
#include <utility>

namespace perlin::ui {
    namespace {
        std::function<std::string()> gGetClipboard;
        std::function<void(const std::string&)> gSetClipboard;
        constexpr size_t kUndoDepth = 100;

        bool Continuation(char c) {
            return (static_cast<unsigned char>(c) & 0xC0) == 0x80;
        }

        size_t Prev(const std::string& s, size_t i) {
            if (i == 0)
                return 0;
            i--;
            while (i > 0 && Continuation(s[i]))
                i--;
            return i;
        }

        size_t Next(const std::string& s, size_t i) {
            if (i >= s.size())
                return s.size();
            i++;
            while (i < s.size() && Continuation(s[i]))
                i++;
            return i;
        }

        bool Space(const std::string& s, size_t i) {
            return i < s.size() && (s[i] == ' ' || s[i] == '\n' || s[i] == '\t');
        }

        size_t PrevWord(const std::string& s, size_t i) {
            while (i > 0 && Space(s, Prev(s, i)))
                i = Prev(s, i);
            while (i > 0 && !Space(s, Prev(s, i)))
                i = Prev(s, i);
            return i;
        }

        size_t NextWord(const std::string& s, size_t i) {
            while (i < s.size() && Space(s, i))
                i = Next(s, i);
            while (i < s.size() && !Space(s, i))
                i = Next(s, i);
            return i;
        }

        size_t AdjacentPosition(const std::string& text, size_t caret, bool backward, bool byWord) {
            if (backward)
                return byWord ? PrevWord(text, caret) : Prev(text, caret);
            return byWord ? NextWord(text, caret) : Next(text, caret);
        }

        // The editor masks continuation bytes even when malformed. Only an unknown
        // lead or truncated sequence consumes a single byte as a replacement.
        bool DecodeUtf8(const std::string& text, size_t& offset, uint32_t& codepoint) {
            if (offset >= text.size())
                return false;
            const auto lead = static_cast<unsigned char>(text[offset]);
            if (lead < 0x80) {
                codepoint = lead;
                ++offset;
                return true;
            }

            size_t continuationBytes = 0;
            if ((lead & 0xE0) == 0xC0)
                continuationBytes = 1;
            else if ((lead & 0xF0) == 0xE0)
                continuationBytes = 2;
            else if ((lead & 0xF8) == 0xF0)
                continuationBytes = 3;

            if (!continuationBytes || continuationBytes >= text.size() - offset) {
                ++offset;
                codepoint = 0xFFFD;
                return true;
            }
            constexpr unsigned char payloadMask[] = {0x7F, 0x1F, 0x0F, 0x07};
            codepoint = lead & payloadMask[continuationBytes];
            for (size_t i = 1; i <= continuationBytes; ++i)
                codepoint = (codepoint << 6) | (static_cast<unsigned char>(text[offset + i]) & 0x3F);
            offset += continuationBytes + 1;
            return true;
        }
    }

    TextEdit& TextEdit::Focused() {
        static TextEdit edit;
        return edit;
    }

    bool TextEdit::CopyToClipboard(const std::string& text) {
        if (!gSetClipboard)
            return false;
        gSetClipboard(text);
        return true;
    }

    void TextEdit::SetClipboard(std::function<std::string()> get,
                                std::function<void(const std::string&)> set) {
        gGetClipboard = std::move(get);
        gSetClipboard = std::move(set);
    }

    void TextEdit::Attach(std::string& text) {
        if (target == &text && seen == text)
            return;
        target = &text;
        seen = text;
        caret = anchor = text.size();
        undo.clear();
        redo.clear();
        typing = false;
    }

    void TextEdit::Push(const std::string& text, bool coalesce) {
        if (coalesce && typing)
            return;
        undo.push_back({text, caret, anchor});
        if (undo.size() > kUndoDepth)
            undo.erase(undo.begin());
        redo.clear();
        typing = coalesce;
    }

    bool TextEdit::Erase(std::string& text) {
        if (caret == anchor)
            return false;
        const size_t begin = std::min(caret, anchor), end = std::max(caret, anchor);
        text.erase(begin, end - begin);
        caret = anchor = begin;
        return true;
    }

    void TextEdit::Insert(std::string& text, const std::string& inserted, const TextLimits& limits,
                          bool coalesce) {
        const size_t start = std::min(caret, anchor), end = std::max(caret, anchor);
        const size_t retained = text.size() - (end - start);
        std::string filtered;
        size_t characterCount = 0;
        for (size_t k = 0; k < text.size(); k++)
            if (k < start || k >= end)
                characterCount += Continuation(text[k]) ? 0 : 1;
        for (size_t i = 0; i < inserted.size();) {
            uint32_t codepoint = 0;
            if (!DecodeUtf8(inserted, i, codepoint))
                break;
            if (codepoint == '\r')
                continue;
            if (codepoint == '\n' && !limits.multiline)
                codepoint = ' ';
            if ((codepoint < 32 && codepoint != '\n') || codepoint == 127)
                continue;
            if (limits.accept && !limits.accept(codepoint))
                continue;
            std::string encoded;
            AppendUtf8(encoded, codepoint);
            if (retained + filtered.size() + encoded.size() > limits.maxBytes ||
                characterCount >= limits.maxChars)
                break;
            filtered += encoded;
            characterCount++;
        }
        if (filtered.empty())
            return;
        Push(text, coalesce);
        text.replace(start, end - start, filtered);
        caret = anchor = start + filtered.size();
    }

    bool TextEdit::Apply(const InputManager::Typed& event, std::string& text, size_t& externalCaret,
                         const TextLimits& limits) {
        Attach(text);
        if (const size_t at = std::min(externalCaret, text.size()); at != caret) {
            caret = anchor = at;
            typing = false;
        }
        const bool handled = Apply(event, text, limits);
        externalCaret = caret;
        return handled;
    }

    bool TextEdit::Apply(const InputManager::Typed& event, std::string& text, const TextLimits& limits) {
        Attach(text);
        caret = std::min(caret, text.size());
        anchor = std::min(anchor, text.size());
        bool handled = true;
        if (event.character) {
            if (event.ctrl)
                return true;
            const uint32_t codepoint = static_cast<uint32_t>(event.key);
            if (codepoint < 32 || codepoint == 127)
                return false;
            std::string inserted;
            AppendUtf8(inserted, codepoint);
            Insert(text, inserted, limits, true);
        } else if (event.ctrl && event.key == 'A') {
            anchor = 0;
            caret = text.size();
        } else if (event.ctrl && (event.key == 'C' || event.key == 'X')) {
            if (caret != anchor) {
                const size_t begin = std::min(caret, anchor), end = std::max(caret, anchor);
                if (gSetClipboard)
                    gSetClipboard(text.substr(begin, end - begin));
                if (event.key == 'X') {
                    Push(text, false);
                    Erase(text);
                }
            }
        } else if (event.ctrl && event.key == 'V') {
            const std::string clip = gGetClipboard ? gGetClipboard() : std::string();
            if (!clip.empty())
                Insert(text, clip, limits, false);
        } else if (event.ctrl && (event.key == 'Z' || event.key == 'Y')) {
            const bool isUndo = event.key == 'Z' && !event.shift;
            auto& from = isUndo ? undo : redo;
            auto& to = isUndo ? redo : undo;
            if (!from.empty()) {
                to.push_back({text, caret, anchor});
                const Snapshot snapshot = from.back();
                from.pop_back();
                text = snapshot.text;
                caret = std::min(snapshot.caret, text.size());
                anchor = std::min(snapshot.anchor, text.size());
            }
            typing = false;
        } else if (event.key == Key::Left || event.key == Key::Right) {
            const bool left = event.key == Key::Left;
            if (caret != anchor && !event.shift) {
                caret = anchor = left ? std::min(caret, anchor) : std::max(caret, anchor);
            } else {
                caret = AdjacentPosition(text, caret, left, event.ctrl);
                if (!event.shift)
                    anchor = caret;
            }
            typing = false;
        } else if (event.key == Key::Home || event.key == Key::End) {
            caret = event.key == Key::Home ? 0 : text.size();
            if (!event.shift)
                anchor = caret;
            typing = false;
        } else if (event.key == Key::Backspace || event.key == Key::Delete) {
            if (caret != anchor) {
                Push(text, false);
                Erase(text);
            } else {
                const bool back = event.key == Key::Backspace;
                const size_t other = AdjacentPosition(text, caret, back, event.ctrl);
                if (other != caret) {
                    Push(text, false);
                    const size_t begin = std::min(other, caret), end = std::max(other, caret);
                    text.erase(begin, end - begin);
                    caret = anchor = begin;
                }
            }
        } else {
            handled = false;
        }
        seen = text;
        return handled;
    }

    void TextEdit::ReplaceRange(std::string& text, size_t& externalCaret, size_t begin, size_t end,
                                const std::string& value) {
        Attach(text);
        if (begin > end || end > text.size())
            return;
        if (caret != std::min(externalCaret, text.size()))
            caret = anchor = std::min(externalCaret, text.size());
        Push(text, false);
        text.replace(begin, end - begin, value);
        externalCaret = caret = anchor = begin + value.size();
        seen = text;
    }

    void TextEdit::State(const std::string& text, size_t& outCaret, size_t& selStart, size_t& selEnd) const {
        if (target && seen == text) {
            outCaret = std::min(caret, text.size());
            selStart = std::min(std::min(caret, anchor), text.size());
            selEnd = std::min(std::max(caret, anchor), text.size());
            return;
        }
        outCaret = selStart = selEnd = text.size();
    }

    std::string TextFieldPlain(const std::string& value, bool caretOn) {
        size_t caret = 0, selectionStart = 0, selectionEnd = 0;
        TextEdit::Focused().State(value, caret, selectionStart, selectionEnd);
        if (!caretOn)
            return value;
        return caret >= value.size() ? value + "_" : value.substr(0, caret) + "|" + value.substr(caret);
    }

    std::vector<SceneRun> TextFieldRuns(const std::string& value, bool caretOn) {
        size_t caret = 0, selectionStart = 0, selectionEnd = 0;
        TextEdit::Focused().State(value, caret, selectionStart, selectionEnd);
        std::vector<SceneRun> runs;
        const auto appendText = [&](const std::string& segment) {
            if (segment.empty())
                return;
            SceneRun run;
            run.text = segment;
            runs.push_back(std::move(run));
        };
        const auto appendCaret = [&](size_t at) {
            if (!caretOn || at != caret)
                return;
            SceneRun run;
            if (at >= value.size()) {
                run.text = "_";
            } else {
                run.text = "|";
                run.display = "inline-block";
                run.width = "0px";
                run.overflow = "visible";
            }
            runs.push_back(std::move(run));
        };
        appendText(value.substr(0, selectionStart));
        appendCaret(selectionStart);
        if (selectionEnd > selectionStart) {
            SceneRun run;
            run.text = value.substr(selectionStart, selectionEnd - selectionStart);
            run.colored = "1";
            run.color = "#ffffff";
            run.background = "#3d6bffb4";
            runs.push_back(std::move(run));
            appendCaret(selectionEnd);
        }
        appendText(value.substr(selectionEnd));
        return runs;
    }
}
