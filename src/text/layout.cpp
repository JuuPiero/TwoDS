// TwoDS - UTF-8 decoding and text layout (whitespace, word wrap, alignment).
#include <cmath>
#include "two/text.h"

namespace two {

void decodeUtf8(const std::string& s, std::vector<uint32_t>& out) {
    out.clear();
    const unsigned char* p = (const unsigned char*)s.data();
    const unsigned char* e = p + s.size();
    while (p < e) {
        uint32_t c = *p++;
        int extra = 0;
        if (c < 0x80) {
        } else if ((c & 0xE0) == 0xC0) { c &= 0x1F; extra = 1; }
        else if ((c & 0xF0) == 0xE0) { c &= 0x0F; extra = 2; }
        else if ((c & 0xF8) == 0xF0) { c &= 0x07; extra = 3; }
        else { out.push_back(0xFFFD); continue; }
        bool bad = false;
        for (int i = 0; i < extra; i++) {
            if (p >= e || (*p & 0xC0) != 0x80) { bad = true; break; }
            c = (c << 6) | (*p++ & 0x3F);
        }
        out.push_back(bad ? 0xFFFD : c);
    }
}

namespace {
inline bool isSpace(uint32_t c) { return c == ' ' || c == '\t'; }
inline bool isBreak(uint32_t c) { return c == '\n'; }

struct Item {
    uint32_t cp;
    float w;  // advance incl. letter spacing (kerning folded into the previous item)
};
}  // namespace

void layoutText(const std::vector<uint32_t>& input, const TextStyle& style, GlyphMetrics& m, TextLayout& out) {
    out.glyphs.clear();
    out.lineWidths.clear();
    out.lineHeight = style.lineHeight > 0 ? style.lineHeight : m.lineHeight();
    out.ascent = m.ascent();

    // 1. whitespace handling
    std::vector<uint32_t> cps;
    cps.reserve(input.size());
    bool collapseSpaces = style.whiteSpace != WhiteSpace::Pre;
    bool keepBreaks = style.whiteSpace != WhiteSpace::Normal;
    for (uint32_t c : input) {
        if (c == '\r') continue;
        if (c == '\t' && !collapseSpaces) c = ' ';
        if (isBreak(c) && !keepBreaks) c = ' ';
        if (collapseSpaces && isSpace(c)) {
            c = ' ';
            if (!cps.empty() && (cps.back() == ' ' || cps.back() == '\n')) continue;
        }
        if (collapseSpaces && c == '\n' && !cps.empty() && cps.back() == ' ') cps.pop_back();
        cps.push_back(c);
    }
    if (collapseSpaces) {
        while (!cps.empty() && cps.back() == ' ') cps.pop_back();
        size_t s = 0;
        while (s < cps.size() && cps[s] == ' ') s++;
        cps.erase(cps.begin(), cps.begin() + (long)s);
    }

    // 2. lines of items
    std::vector<std::vector<Item>> lines(1);
    const float wrap = style.wordWrap ? style.wordWrapWidth : INFINITY;
    auto advanceOf = [&](uint32_t c) { return m.advance(c) + style.letterSpacing; };
    auto lineWidth = [](const std::vector<Item>& l) {
        float w = 0;
        for (auto& it : l) w += it.w;
        return w;
    };
    size_t i = 0, n = cps.size();
    float cur = 0;
    while (i < n) {
        uint32_t c = cps[i];
        if (isBreak(c)) {
            lines.emplace_back();
            cur = 0;
            i++;
            continue;
        }
        if (isSpace(c)) {
            float w = advanceOf(c);
            // spaces never start a wrapped line (they are dropped at the wrap point)
            if (style.wordWrap && cur + w > wrap && !lines.back().empty()) {
                lines.emplace_back();
                cur = 0;
                i++;
                continue;
            }
            lines.back().push_back({c, w});
            cur += w;
            i++;
            continue;
        }
        // a word
        size_t j = i;
        float ww = 0;
        std::vector<Item> word;
        while (j < n && !isSpace(cps[j]) && !isBreak(cps[j])) {
            float a = advanceOf(cps[j]);
            if (j + 1 < n && !isSpace(cps[j + 1]) && !isBreak(cps[j + 1])) a += m.kerning(cps[j], cps[j + 1]);
            word.push_back({cps[j], a});
            ww += a;
            j++;
        }
        if (style.wordWrap && cur + ww > wrap && cur > 0) {
            // wrap before the word, dropping trailing spaces
            auto& l = lines.back();
            while (!l.empty() && isSpace(l.back().cp)) l.pop_back();
            lines.emplace_back();
            cur = 0;
        }
        if (style.wordWrap && style.breakWords && ww > wrap) {
            for (auto& it : word) {
                if (cur + it.w > wrap && cur > 0) {
                    lines.emplace_back();
                    cur = 0;
                }
                lines.back().push_back(it);
                cur += it.w;
            }
        } else {
            for (auto& it : word) lines.back().push_back(it);
            cur += ww;
        }
        i = j;
    }
    // trailing spaces do not count (wrapped lines)
    if (style.wordWrap)
        for (auto& l : lines)
            while (!l.empty() && isSpace(l.back().cp)) l.pop_back();

    // 3. positions + alignment
    float maxW = 0;
    for (auto& l : lines) {
        float w = lineWidth(l);
        out.lineWidths.push_back(w);
        if (w > maxW) maxW = w;
    }
    out.width = maxW;
    int nl = (int)lines.size();
    out.height = nl * out.lineHeight + (nl > 1 ? (nl - 1) * style.leading : 0);
    for (int li = 0; li < nl; li++) {
        auto& l = lines[li];
        float lw = out.lineWidths[li];
        float x = 0, spaceExtra = 0;
        switch (style.align) {
            case TextAlign::Center: x = (maxW - lw) * 0.5f; break;
            case TextAlign::Right: x = maxW - lw; break;
            case TextAlign::Justify: {
                if (li < nl - 1) {
                    int spaces = 0;
                    for (auto& it : l) spaces += isSpace(it.cp);
                    if (spaces) spaceExtra = (maxW - lw) / spaces;
                }
                break;
            }
            default: break;
        }
        for (auto& it : l) {
            if (isSpace(it.cp)) {
                x += it.w + spaceExtra;
                continue;
            }
            out.glyphs.push_back({it.cp, x, li});
            x += it.w;
        }
        if (style.align == TextAlign::Justify && spaceExtra > 0) out.lineWidths[li] = maxW;
    }
}

}  // namespace two
