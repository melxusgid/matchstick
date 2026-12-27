// Reads headlines out of an RSS feed piece by piece, so the feed never has to fit in memory,
// and turns their text into the plain ASCII the fonts can show. No Arduino code, so it is
// tested on a computer: see test/run.sh.
#pragma once

#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

// ---------------------------------------------------------------- text cleaning

// What to show for a character; "" for one that is best left out.
inline const char *asciiFor(uint32_t cp) {
    static const char *const WINDOWS[] = {  // 0x80 to 0x9F, as old Windows pages use them
        "EUR", "", "'", "f", "\"", "...", "", "", "^", "%", "S", "<", "OE", "", "Z", "",
        "", "'", "'", "\"", "\"", "-", "-", "-", "~", "TM", "s", ">", "oe", "", "z", "Y",
    };
    static const char *const LATIN[] = {  // 0xA0 to 0x17F
        " ", "!", "c", "GBP", "", "JPY", "|", "S", "", "(c)", "a", "\"", "-", "", "(R)", "",
        "deg", "+/-", "2", "3", "'", "u", "", "-", "", "1", "o", "\"", "1/4", "1/2", "3/4", "?",
        "A", "A", "A", "A", "A", "A", "AE", "C", "E", "E", "E", "E", "I", "I", "I", "I",
        "D", "N", "O", "O", "O", "O", "O", "x", "O", "U", "U", "U", "U", "Y", "Th", "ss",
        "a", "a", "a", "a", "a", "a", "ae", "c", "e", "e", "e", "e", "i", "i", "i", "i",
        "d", "n", "o", "o", "o", "o", "o", "/", "o", "u", "u", "u", "u", "y", "th", "y",
        "A", "a", "A", "a", "A", "a", "C", "c", "C", "c", "C", "c", "C", "c", "D", "d",
        "D", "d", "E", "e", "E", "e", "E", "e", "E", "e", "E", "e", "G", "g", "G", "g",
        "G", "g", "G", "g", "H", "h", "H", "h", "I", "i", "I", "i", "I", "i", "I", "i",
        "I", "i", "IJ", "ij", "J", "j", "K", "k", "k", "L", "l", "L", "l", "L", "l", "L",
        "l", "L", "l", "N", "n", "N", "n", "N", "n", "'n", "N", "n", "O", "o", "O", "o",
        "O", "o", "OE", "oe", "R", "r", "R", "r", "R", "r", "S", "s", "S", "s", "S", "s",
        "S", "s", "T", "t", "T", "t", "T", "t", "U", "u", "U", "u", "U", "u", "U", "u",
        "U", "u", "U", "u", "W", "w", "Y", "y", "Y", "Z", "z", "Z", "z", "Z", "z", "s",
    };
    static_assert(sizeof LATIN / sizeof LATIN[0] == 0x180 - 0xA0, "one entry per character");
    static char one[2];

    if (cp < 0x20 || cp == 0x7F) return " ";
    if (cp < 0x7F) {
        one[0] = (char)cp;
        return one;
    }
    if (cp < 0xA0) return WINDOWS[cp - 0x80];
    if (cp < 0x180) return LATIN[cp - 0xA0];
    if (cp >= 0x300 && cp <= 0x36F) return "";  // accents that follow their letter
    if (cp >= 0x2000 && cp <= 0x200A) return " ";
    if (cp >= 0x200B && cp <= 0x200F) return "";
    if (cp >= 0x2010 && cp <= 0x2015) return "-";
    if (cp >= 0x2018 && cp <= 0x201B) return "'";
    if (cp >= 0x201C && cp <= 0x201F) return "\"";
    if (cp >= 0x202A && cp <= 0x202E) return "";
    if (cp >= 0x2600 && cp <= 0x27BF) return "";  // symbols and emoji
    if (cp >= 0xFE00 && cp <= 0xFE0F) return "";
    if (cp >= 0x1F000 && cp <= 0x1FFFF) return "";
    switch (cp) {
        case 0x218: return "S";
        case 0x219: return "s";
        case 0x21A: return "T";
        case 0x21B: return "t";
        case 0x2BB: case 0x2BC: case 0x2032: return "'";
        case 0x2033: return "\"";
        case 0x2022: case 0x2212: return "-";
        case 0x2026: return "...";
        case 0x2028: case 0x2029: case 0x202F: case 0x205F: case 0x3000: return " ";
        case 0x2039: return "<";
        case 0x203A: return ">";
        case 0x2044: return "/";
        case 0x2060: case 0xFEFF: return "";
        case 0x20AC: return "EUR";
        case 0x2122: return "TM";
    }
    return "?";
}

// Reads an entity such as "rsquo;" or "#8217;" (s is just after the &).
// Returns its length, or 0 if it is not one we know.
inline size_t readEntity(const char *s, uint32_t &cp) {
    static const struct { const char *name; uint32_t cp; } NAMED[] = {
        {"amp", '&'}, {"lt", '<'}, {"gt", '>'}, {"quot", '"'}, {"apos", '\''}, {"nbsp", ' '},
        {"lsquo", '\''}, {"rsquo", '\''}, {"ldquo", '"'}, {"rdquo", '"'}, {"ndash", '-'}, {"mdash", '-'},
        {"hellip", 0x2026}, {"euro", 0x20AC}, {"pound", 0xA3}, {"szlig", 0xDF}, {"aelig", 0xE6}, {"AElig", 0xC6},
    };
    static const char *const ACCENTS[] = {"acute", "grave", "circ", "uml", "tilde", "ring", "cedil", "slash", "caron"};

    size_t n = 0;
    while (n < 10 && s[n] && s[n] != ';') n++;
    if (n < 2 || s[n] != ';') return 0;

    if (s[0] == '#') {
        bool hex = s[1] == 'x' || s[1] == 'X';
        const char *digits = s + (hex ? 2 : 1);
        if (!strchr(hex ? "0123456789abcdefABCDEF" : "0123456789", *digits)) return 0;
        char *end;
        cp = strtoul(digits, &end, hex ? 16 : 10);
        return end == s + n ? n + 1 : 0;
    }
    for (auto &e : NAMED) {
        if (strlen(e.name) == n && !strncmp(e.name, s, n)) {
            cp = e.cp;
            return n + 1;
        }
    }
    for (const char *accent : ACCENTS) {  // &eacute; is shown as e
        if (strlen(accent) == n - 1 && !strncmp(accent, s + 1, n - 1)) {
            cp = (uint8_t)s[0];
            return n + 1;
        }
    }
    return 0;
}

// Reads one UTF-8 character. A byte that is not UTF-8 is taken as Windows-1252.
inline size_t readUtf8(const char *s, uint32_t &cp) {
    uint8_t first = (uint8_t)*s;
    cp = first;
    size_t n = first >= 0xF0 && first < 0xF5 ? 4 : first >= 0xE0 && first < 0xF0 ? 3 : first >= 0xC2 && first < 0xE0 ? 2 : 1;
    if (n == 1) return 1;
    uint32_t value = first & (0x7F >> n);
    for (size_t i = 1; i < n; i++) {
        if ((s[i] & 0xC0) != 0x80) return 1;
        value = value << 6 | (s[i] & 0x3F);
    }
    cp = value;
    return n;
}

// Decodes entities and UTF-8 to ASCII and tidies the spaces.
inline void cleanTitle(const char *in, char *out, size_t size) {
    size_t len = 0;
    while (*in) {
        uint32_t cp;
        if (*in == '&') {
            const char *s = in + 1;
            while (!strncmp(s, "amp;", 4)) s += 4;  // some feeds encode twice: &amp;#8217;
            size_t n = readEntity(s, cp);
            if (!n) cp = '&';
            in = s + n;
        } else {
            in += readUtf8(in, cp);
        }
        const char *text = asciiFor(cp);
        if (*text == ' ' && (len == 0 || out[len - 1] == ' ')) continue;
        size_t n = strlen(text);
        if (len + n >= size) break;
        memcpy(out + len, text, n);
        len += n;
    }
    while (len && out[len - 1] == ' ') len--;
    out[len] = 0;
}

// ---------------------------------------------------------------- feed reading

// Calls found() with the cleaned <title> of each <item>, until it has seen enough of them.
class TitleReader {
public:
    using Found = void (*)(const char *title, void *arg);

    TitleReader(int wanted, Found found, void *arg) : wanted(wanted), found(found), arg(arg) {}

    int count() const { return titles; }
    bool done() const { return titles >= wanted; }

    // Returns false once there are enough titles.
    bool feed(const uint8_t *data, size_t n) {
        for (size_t i = 0; i < n && !done(); i++) feed((char)data[i]);
        return !done();
    }

private:
    enum State { TEXT, TAG, CDATA, COMMENT };

    void feed(char c) {
        switch (state) {
            case TEXT:
                if (c == '<') {
                    state = TAG;
                    nameLen = 0;
                    nameEnded = false;
                    quote = previous = 0;
                } else {
                    add(c);
                }
                break;

            case TAG:
                if (quote) {
                    if (c == quote) quote = 0;
                } else if (c == '>') {
                    state = TEXT;
                    name[nameLen] = 0;
                    tag(previous == '/');
                } else if (nameEnded) {
                    if (c == '"' || c == '\'') quote = c;
                } else if (strchr(" \t\r\n", c) || (c == '/' && nameLen) || nameLen == sizeof name - 1) {
                    nameEnded = true;
                } else {
                    name[nameLen++] = c;
                    marks = 0;
                    if (nameLen == 3 && !memcmp(name, "!--", 3)) state = COMMENT;
                    if (nameLen == 8 && !memcmp(name, "![CDATA[", 8)) state = CDATA;
                }
                previous = c;
                break;

            case CDATA:  // ends at ]]>
                if (c == ']' && marks < 2) {
                    marks++;
                } else if (c == '>' && marks == 2) {
                    state = TEXT;
                } else if (c == ']') {
                    add(c);
                } else {
                    for (; marks; marks--) add(']');
                    add(c);
                }
                break;

            case COMMENT:  // ends at -->
                if (c == '>' && marks == 2) state = TEXT;
                else if (c != '-') marks = 0;
                else if (marks < 2) marks++;
                break;
        }
    }

    void tag(bool empty) {
        if (!strcmp(name, "item")) {
            inItem = !empty;
            inTitle = hasTitle = false;
        } else if (!strcmp(name, "/item")) {
            inItem = inTitle = false;
        } else if (!strcmp(name, "title") && inItem && !hasTitle && !empty) {
            inTitle = true;
            cut = false;
            len = 0;
        } else if (!strcmp(name, "/title") && inTitle) {
            inTitle = false;
            finishTitle();
        }
    }

    void add(char c) {
        if (!inTitle) return;
        if (len < sizeof raw - 4) raw[len++] = c;  // room for "..."
        else cut = true;
    }

    void finishTitle() {
        if (cut) {  // back to a whole word
            size_t end = len;
            while (end && raw[end - 1] != ' ') end--;
            if (end) len = end - 1;
            else while (len && (raw[len - 1] & 0x80)) len--;
            memcpy(raw + len, "...", 3);
            len += 3;
        }
        raw[len] = 0;
        char clean[sizeof raw];
        cleanTitle(raw, clean, sizeof clean);
        if (!clean[0]) return;
        hasTitle = true;
        titles++;
        found(clean, arg);
    }

    int wanted;
    Found found;
    void *arg;
    int titles = 0;

    State state = TEXT;
    char name[12];
    size_t nameLen = 0;
    bool nameEnded = false;
    char quote = 0, previous = 0;
    int marks = 0;  // how much of ]]> or --> has been seen

    bool inItem = false, inTitle = false, hasTitle = false, cut = false;
    char raw[512];
    size_t len = 0;
};
