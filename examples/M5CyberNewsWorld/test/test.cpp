#include "../FeedTitles.h"

#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

static int failures = 0;

static void same(const std::string &what, const std::string &got, const std::string &want) {
    if (got == want) return;
    failures++;
    printf("FAIL %s\n  got  [%s]\n  want [%s]\n", what.c_str(), got.c_str(), want.c_str());
}

static std::string clean(const std::string &in, size_t size = 512) {
    std::vector<char> out(size);  // its own allocation, so the sanitizer sees an overrun
    cleanTitle(in.c_str(), out.data(), size);
    return out.data();
}

// Titles joined with |
static std::string titles(const std::string &xml, size_t chunk, int wanted = 15) {
    std::string all;
    TitleReader reader(wanted, [](const char *t, void *arg) {
        std::string &s = *(std::string *)arg;
        if (!s.empty()) s += '|';
        s += t;
    }, &all);
    for (size_t i = 0; i < xml.size(); i += chunk) {
        std::string part = xml.substr(i, chunk);
        if (!reader.feed((const uint8_t *)part.data(), part.size())) break;
    }
    return all;
}

static void feed(const char *what, const std::string &xml, const std::string &want, int wanted = 15) {
    for (size_t chunk : {1, 7, 1024})
        same(std::string(what) + ", chunk " + std::to_string(chunk), titles(xml, chunk, wanted), want);
}

int main(int argc, char **argv) {
    same("plain", clean("  Two \n\t words  "), "Two words");
    same("entities", clean("&lt;a&gt; &quot;b&quot; &apos;c&apos; &#039;d&#039; AT&amp;T"), "<a> \"b\" 'c' 'd' AT&T");
    same("numeric", clean("It&#8217;s &#x2019;&#X2019; &#8211; &#233;&#xe9;"), "It's '' - ee");
    same("numeric, old Windows", clean("It&#146;s"), "It's");
    same("named", clean("caf&eacute; &Uuml;ber &ntilde; Malm&ouml; &hellip; &pound;5 &nbsp; x"), "cafe Uber n Malmo ... GBP5 x");
    same("encoded twice", clean("It&amp;#8217;s &amp;amp; &amp;quot;"), "It's & \"");
    same("not entities", clean("A & B &unknown; Q&A; &#; &#x; &#12z; &#-5; &"), "A & B &unknown; Q&A; &#; &#x; &#12z; &#-5; &");
    same("bad numbers", clean("a&#0;b&#99999999;c"), "a b?c");
    same("utf-8", clean("caf\u00e9 \u00c9t\u00e9 S\u00e3o \u0141\u00f3d\u017a \u015eahin \u0219i stra\u00dfe"), "cafe Ete Sao Lodz Sahin si strasse");
    same("utf-8 punctuation", clean("\u201cHi\u201d \u2018a\u2019 b\u2013c\u2014d\u2026 \u20ac5 \u00a35"), "\"Hi\" 'a' b-c-d... EUR5 GBP5");
    same("bytes shared with Windows-1252", clean("\u0412 \u00d2 \u0152 \u011f"), "? O OE g");
    same("combining accent", clean("e\u0301"), "e");
    same("spaces and emoji", clean("a\u00a0b\u200bc \U0001F600 d"), "a bc d");
    same("lone Windows bytes", clean("It\x92s caf\xe9 \x93x\x94 \x85"), "It's cafe \"x\" ...");
    same("cut utf-8", clean("ab\xe2\x80"), "abaEUR");
    same("small buffer", clean("abcdef", 4), "abc");

    feed("only item titles",
         "<?xml version=\"1.0\"?><rss><channel><title>Channel</title><image><title>Logo</title></image>"
         "<item><title>One</title><media:title>Photo</media:title><description>x</description></item>"
         "<item><media:title>Photo</media:title><title>Two</title><title>Again</title></item>"
         "<title>Outside</title></channel></rss>",
         "One|Two");
    feed("attributes",
         "<item rdf:about=\"a>b\"><title type='x>y' lang=\"en\">One</title ></item><item\n><title\n>Two</title></item>",
         "One|Two");
    feed("cdata",
         "<item><title><![CDATA[A ]] b]c <b> & d]]]></title></item><item><title> x <![CDATA[y]]> z </title></item>",
         "A ]] b]c <b> & d]|x y z");
    feed("tags inside cdata and comments",
         "<item><description><![CDATA[<title>No</title></item>]]></description><!-- <title>No</title> - -- > --><title>Yes</title></item>",
         "Yes");
    feed("empty titles",
         "<item><title/></item><item><title></title></item><item><title><![CDATA[ ]]></title></item><item/><title>No</title><item><title>Yes</title></item>",
         "Yes");
    feed("unclosed title", "<item><title>Lost</item><item><title>Kept</title></item><item><title>Half", "Kept");
    feed("long tag names", "<item><averyveryverylongname a='1'>x</averyveryverylongname><titles>No</titles><title>Yes</title></item>", "Yes");
    feed("stops at the limit", "<item><title>1</title></item><item><title>2</title></item><item><title>3</title></item>", "1|2", 2);
    feed("entities and utf-8 across chunks", "<item><title>It&#8217;s caf\u00e9 \u2013 &amp;quot;ok&amp;quot;</title></item>", "It's cafe - \"ok\"");
    feed("not a feed", "<html><head><title>502</title></head></html>", "");

    std::string words;
    while (words.size() < 3000) words += "headline ";
    std::string xml = "<item><title>" + words + "</title></item><item><title>Next</title></item>";
    std::string want = words.substr(0, 503) + "...|Next";  // 56 whole words
    feed("very long title", xml, want.replace(0, 503, words.substr(0, 56 * 9 - 1)));
    feed("very long word", "<item><title>" + std::string(3000, 'x') + "</title></item>", std::string(508, 'x') + "...");

    // Real feeds can be named on the command line; each chunk size must give the same titles.
    for (int i = 1; i < argc; i++) {
        std::ifstream file(argv[i]);
        std::stringstream text;
        text << file.rdbuf();
        std::string all = titles(text.str(), 1024);
        same(argv[i], titles(text.str(), 1), all);
        same(argv[i], titles(text.str(), 7), all);
        for (char &c : all) if (c == '|') c = '\n';
        printf("%s\n%s\n", argv[i], all.c_str());
    }

    puts(failures ? "FAILED" : "all tests passed");
    return failures != 0;
}
