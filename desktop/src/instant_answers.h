#pragma once

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cwctype>
#include <iomanip>
#include <sstream>
#include <string>
#include <vector>

#include "browser_store.h"

struct SpotlightInstantAnswer {
    bool valid = false;
    bool isMath = false;
    std::wstring badge;     // e.g. L"MATH", L"CONVERT", L"DEFINE", L"ANSWER"
    std::wstring title;     // Main answer text
    std::wstring subtitle;  // Expression or definition/summary snippet
    std::wstring copyText;  // Exact text copied to clipboard on click
};

namespace nanami {

namespace detail {

inline std::wstring TrimStrW(std::wstring s) {
    while (!s.empty() && iswspace(s.front())) s.erase(s.begin());
    while (!s.empty() && iswspace(s.back())) s.pop_back();
    return s;
}

inline std::wstring ToLowerStrW(std::wstring s) {
    for (auto& ch : s) ch = static_cast<wchar_t>(towlower(ch));
    return s;
}

inline std::wstring FormatNumberW(double v) {
    if (!std::isfinite(v)) return {};
    if (std::fabs(v) < 1e-12) v = 0.0;
    double rounded = std::round(v);
    if (std::fabs(v - rounded) < 1e-9 && std::fabs(rounded) < 1e15) {
        long long iv = static_cast<long long>(rounded);
        return std::to_wstring(iv);
    }
    std::wostringstream oss;
    if (std::fabs(v) >= 1e12 || (std::fabs(v) > 0.0 && std::fabs(v) < 1e-6)) {
        oss << std::setprecision(8) << v;
    } else {
        oss << std::fixed << std::setprecision(6) << v;
        std::wstring s = oss.str();
        if (s.find(L'.') != std::wstring::npos) {
            while (!s.empty() && s.back() == L'0') s.pop_back();
            if (!s.empty() && s.back() == L'.') s.pop_back();
        }
        return s;
    }
    return oss.str();
}

inline std::wstring UrlEncodeUtf8W(const std::wstring& w) {
    int len = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    if (len <= 0) return {};
    std::string utf8(static_cast<size_t>(len), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), static_cast<int>(w.size()), utf8.data(), len, nullptr, nullptr);
    std::wstring out;
    const wchar_t* hex = L"0123456789ABCDEF";
    for (unsigned char c : utf8) {
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.' || c == '~') {
            out.push_back(static_cast<wchar_t>(c));
        } else if (c == ' ') {
            out += L"%20";
        } else {
            out.push_back(L'%');
            out.push_back(hex[(c >> 4) & 0xF]);
            out.push_back(hex[c & 0xF]);
        }
    }
    return out;
}

inline std::wstring Utf8ToWideLocal(const std::string& s) {
    if (s.empty()) return {};
    int len = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), nullptr, 0);
    if (len <= 0) return {};
    std::wstring out(static_cast<size_t>(len), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), out.data(), len);
    return out;
}

// Extract a JSON string value for a given key starting at offset (handles basic \uXXXX, \n, \", \\ escapes)
inline std::wstring ExtractJsonStringField(const std::string& json, const std::string& key, size_t startPos = 0) {
    std::string needle = "\"" + key + "\"";
    size_t pos = json.find(needle, startPos);
    if (pos == std::string::npos) return {};
    pos = json.find(':', pos + needle.size());
    if (pos == std::string::npos) return {};
    ++pos;
    while (pos < json.size() && (json[pos] == ' ' || json[pos] == '\t' || json[pos] == '\r' || json[pos] == '\n')) ++pos;
    if (pos >= json.size() || json[pos] != '"') return {};
    ++pos;
    std::string raw;
    raw.reserve(160);
    while (pos < json.size()) {
        char c = json[pos++];
        if (c == '"') break;
        if (c == '\\' && pos < json.size()) {
            char esc = json[pos++];
            if (esc == '"' || esc == '\\' || esc == '/') raw.push_back(esc);
            else if (esc == 'n' || esc == 'r' || esc == 't') raw.push_back(' ');
            else if (esc == 'u' && pos + 4 <= json.size()) {
                unsigned int cp = 0;
                for (int k = 0; k < 4; ++k) {
                    char h = json[pos + k];
                    cp <<= 4;
                    if (h >= '0' && h <= '9') cp |= static_cast<unsigned int>(h - '0');
                    else if (h >= 'a' && h <= 'f') cp |= static_cast<unsigned int>(h - 'a' + 10);
                    else if (h >= 'A' && h <= 'F') cp |= static_cast<unsigned int>(h - 'A' + 10);
                }
                pos += 4;
                if (cp < 0x80) raw.push_back(static_cast<char>(cp));
                else if (cp < 0x800) {
                    raw.push_back(static_cast<char>(0xC0 | (cp >> 6)));
                    raw.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
                } else {
                    raw.push_back(static_cast<char>(0xE0 | (cp >> 12)));
                    raw.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
                    raw.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
                }
            }
        } else {
            raw.push_back(c);
        }
    }
    return TrimStrW(Utf8ToWideLocal(raw));
}

// Recursive descent math parser
struct MathParser {
    std::wstring s;
    size_t pos = 0;
    bool ok = true;
    bool hasOpOrFn = false;

    void skipWs() {
        while (pos < s.size() && iswspace(s[pos])) ++pos;
    }

    double parseExpr() {
        double v = parseTerm();
        while (ok) {
            skipWs();
            if (pos < s.size() && (s[pos] == L'+' || s[pos] == L'-')) {
                wchar_t op = s[pos++];
                hasOpOrFn = true;
                double rhs = parseTerm();
                v = (op == L'+') ? (v + rhs) : (v - rhs);
            } else break;
        }
        return v;
    }

    double parseTerm() {
        double v = parsePower();
        while (ok) {
            skipWs();
            if (pos < s.size() && (s[pos] == L'*' || s[pos] == L'/' || s[pos] == L'%' || s[pos] == L'x' || s[pos] == 0x00D7 || s[pos] == 0x00F7)) {
                wchar_t op = s[pos++];
                hasOpOrFn = true;
                double rhs = parsePower();
                if (op == L'*' || op == L'x' || op == 0x00D7) v *= rhs;
                else if (op == L'/' || op == 0x00F7) {
                    if (std::fabs(rhs) < 1e-15) { ok = false; return 0.0; }
                    v /= rhs;
                } else {
                    if (std::fabs(rhs) < 1e-15) { ok = false; return 0.0; }
                    v = std::fmod(v, rhs);
                }
            } else break;
        }
        return v;
    }

    double parsePower() {
        double base = parseUnary();
        skipWs();
        if (ok && pos < s.size() && s[pos] == L'^') {
            ++pos;
            hasOpOrFn = true;
            double exp = parsePower();
            base = std::pow(base, exp);
        }
        return base;
    }

    double parseUnary() {
        skipWs();
        if (pos < s.size() && s[pos] == L'+') { ++pos; return parseUnary(); }
        if (pos < s.size() && s[pos] == L'-') { ++pos; return -parseUnary(); }
        return parsePrimary();
    }

    double parsePrimary() {
        skipWs();
        if (pos >= s.size()) { ok = false; return 0.0; }
        if (s[pos] == L'(') {
            ++pos;
            double v = parseExpr();
            skipWs();
            if (pos >= s.size() || s[pos] != L')') { ok = false; return 0.0; }
            ++pos;
            return v;
        }
        if (iswalpha(s[pos])) {
            size_t start = pos;
            while (pos < s.size() && iswalpha(s[pos])) ++pos;
            std::wstring ident = ToLowerStrW(s.substr(start, pos - start));
            if (ident == L"pi") { hasOpOrFn = true; return 3.14159265358979323846; }
            if (ident == L"e") { hasOpOrFn = true; return 2.71828182845904523536; }
            skipWs();
            if (pos >= s.size() || s[pos] != L'(') { ok = false; return 0.0; }
            ++pos;
            double arg = parseExpr();
            skipWs();
            if (pos >= s.size() || s[pos] != L')') { ok = false; return 0.0; }
            ++pos;
            hasOpOrFn = true;
            if (ident == L"sqrt") { if (arg < 0) { ok = false; return 0.0; } return std::sqrt(arg); }
            if (ident == L"abs") return std::fabs(arg);
            if (ident == L"sin") return std::sin(arg);
            if (ident == L"cos") return std::cos(arg);
            if (ident == L"tan") return std::tan(arg);
            if (ident == L"log") { if (arg <= 0) { ok = false; return 0.0; } return std::log10(arg); }
            if (ident == L"ln") { if (arg <= 0) { ok = false; return 0.0; } return std::log(arg); }
            if (ident == L"floor") return std::floor(arg);
            if (ident == L"ceil") return std::ceil(arg);
            if (ident == L"round") return std::round(arg);
            ok = false;
            return 0.0;
        }
        if (iswdigit(s[pos]) || s[pos] == L'.') {
            std::wstring num;
            bool seenDot = false;
            while (pos < s.size() && (iswdigit(s[pos]) || s[pos] == L'.' || s[pos] == L',')) {
                if (s[pos] == L',') { ++pos; continue; }
                if (s[pos] == L'.') {
                    if (seenDot) break;
                    seenDot = true;
                }
                num.push_back(s[pos++]);
            }
            if (num.empty() || num == L".") { ok = false; return 0.0; }
            try {
                return std::stod(num);
            } catch (...) {
                ok = false;
                return 0.0;
            }
        }
        ok = false;
        return 0.0;
    }
};

inline SpotlightInstantAnswer TryUnitConversion(const std::wstring& low) {
    SpotlightInstantAnswer out;
    // Pattern: "<number> <fromUnit> to|in <toUnit>"
    std::wistringstream iss(low);
    std::vector<std::wstring> toks;
    std::wstring tk;
    while (iss >> tk) toks.push_back(tk);
    if (toks.size() == 3 && (toks[1] == L"to" || toks[1] == L"in")) {
        // e.g. "100km to mi"
        size_t split = 0;
        while (split < toks[0].size() && (iswdigit(toks[0][split]) || toks[0][split] == L'.' || toks[0][split] == L'-' || toks[0][split] == L',')) ++split;
        if (split > 0 && split < toks[0].size()) {
            std::wstring n = toks[0].substr(0, split);
            std::wstring u = toks[0].substr(split);
            toks = { n, u, toks[1], toks[2] };
        }
    }
    if (toks.size() != 4 || (toks[2] != L"to" && toks[2] != L"in")) return out;

    std::wstring cleanNum;
    for (wchar_t ch : toks[0]) if (ch != L',') cleanNum.push_back(ch);
    double val = 0.0;
    try {
        size_t consumed = 0;
        val = std::stod(cleanNum, &consumed);
        if (consumed != cleanNum.size()) return out;
    } catch (...) {
        return out;
    }

    auto normUnit = [](const std::wstring& u) -> std::wstring {
        if (u == L"km" || u == L"kilometer" || u == L"kilometers") return L"km";
        if (u == L"mi" || u == L"mile" || u == L"miles") return L"mi";
        if (u == L"m" || u == L"meter" || u == L"meters") return L"m";
        if (u == L"cm" || u == L"centimeter" || u == L"centimeters") return L"cm";
        if (u == L"mm" || u == L"millimeter" || u == L"millimeters") return L"mm";
        if (u == L"ft" || u == L"foot" || u == L"feet") return L"ft";
        if (u == L"in" || u == L"inch" || u == L"inches") return L"in";
        if (u == L"kg" || u == L"kilogram" || u == L"kilograms") return L"kg";
        if (u == L"g" || u == L"gram" || u == L"grams") return L"g";
        if (u == L"lb" || u == L"lbs" || u == L"pound" || u == L"pounds") return L"lb";
        if (u == L"oz" || u == L"ounce" || u == L"ounces") return L"oz";
        if (u == L"c" || u == L"celsius") return L"c";
        if (u == L"f" || u == L"fahrenheit") return L"f";
        if (u == L"k" || u == L"kelvin") return L"k";
        if (u == L"gb") return L"gb";
        if (u == L"mb") return L"mb";
        if (u == L"kb") return L"kb";
        if (u == L"tb") return L"tb";
        if (u == L"l" || u == L"liter" || u == L"liters") return L"l";
        if (u == L"ml" || u == L"milliliter" || u == L"milliliters") return L"ml";
        if (u == L"gal" || u == L"gallon" || u == L"gallons") return L"gal";
        return {};
    };

    std::wstring u1 = normUnit(toks[1]);
    std::wstring u2 = normUnit(toks[3]);
    if (u1.empty() || u2.empty() || u1 == u2) return out;

    double res = 0.0;
    bool matched = false;
    // Temperature
    if ((u1 == L"c" || u1 == L"f" || u1 == L"k") && (u2 == L"c" || u2 == L"f" || u2 == L"k")) {
        double c = (u1 == L"c") ? val : (u1 == L"f" ? (val - 32.0) * 5.0 / 9.0 : (val - 273.15));
        res = (u2 == L"c") ? c : (u2 == L"f" ? (c * 9.0 / 5.0 + 32.0) : (c + 273.15));
        matched = true;
    }
    auto linearGroup = [&](const std::vector<std::pair<std::wstring, double>>& table) {
        double f1 = -1, f2 = -1;
        for (const auto& kv : table) {
            if (kv.first == u1) f1 = kv.second;
            if (kv.first == u2) f2 = kv.second;
        }
        if (f1 > 0 && f2 > 0) { res = val * f1 / f2; matched = true; }
    };
    if (!matched) linearGroup({ {L"mm", 0.001}, {L"cm", 0.01}, {L"m", 1.0}, {L"km", 1000.0}, {L"in", 0.0254}, {L"ft", 0.3048}, {L"mi", 1609.344} });
    if (!matched) linearGroup({ {L"g", 1.0}, {L"kg", 1000.0}, {L"oz", 28.349523125}, {L"lb", 453.59237} });
    if (!matched) linearGroup({ {L"kb", 1.0}, {L"mb", 1024.0}, {L"gb", 1048576.0}, {L"tb", 1073741824.0} });
    if (!matched) linearGroup({ {L"ml", 0.001}, {L"l", 1.0}, {L"gal", 3.785411784} });

    if (!matched) return out;
    std::wstring fmt = FormatNumberW(res);
    if (fmt.empty()) return out;

    out.valid = true;
    out.isMath = true;
    out.badge = L"CONVERT";
    out.title = fmt + L" " + u2;
    out.subtitle = FormatNumberW(val) + L" " + u1 + L" = " + out.title + L"  |  Click to copy";
    out.copyText = out.title;
    return out;
}

} // namespace detail

inline SpotlightInstantAnswer TryEvaluateInstantMath(const std::wstring& raw) {
    SpotlightInstantAnswer out;
    std::wstring trimmed = detail::TrimStrW(raw);
    if (trimmed.size() < 3 || trimmed.size() > 120) return out;

    std::wstring low = detail::ToLowerStrW(trimmed);

    // 1. Unit conversions (e.g. "100 km to mi", "32 c to f")
    out = detail::TryUnitConversion(low);
    if (out.valid) return out;

    // 2. Percentage phrasing: "X% of Y"
    size_t pctOf = low.find(L"% of ");
    if (pctOf != std::wstring::npos) {
        std::wstring aStr = detail::TrimStrW(low.substr(0, pctOf));
        std::wstring bStr = detail::TrimStrW(low.substr(pctOf + 5));
        if (!aStr.empty() && !bStr.empty()) {
            try {
                size_t consumedA = 0;
                size_t consumedB = 0;
                double a = std::stod(aStr, &consumedA);
                double b = std::stod(bStr, &consumedB);
                if (consumedA == aStr.size() && consumedB == bStr.size()) {
                    std::wstring fmt = detail::FormatNumberW((a / 100.0) * b);
                    if (!fmt.empty()) {
                        out.valid = true;
                        out.isMath = true;
                        out.badge = L"MATH";
                        out.title = fmt;
                        out.subtitle = trimmed + L" = " + fmt + L"  |  Click to copy";
                        out.copyText = fmt;
                        return out;
                    }
                }
            } catch (...) {}
        }
    }

    // 3. Strip leading "=" if user typed "= 2+2"
    std::wstring expr = trimmed;
    if (!expr.empty() && expr.front() == L'=') expr = detail::TrimStrW(expr.substr(1));

    // Reject URLs/hostnames early
    if (expr.find(L"://") != std::wstring::npos || expr.find(L"www.") != std::wstring::npos) return out;

    detail::MathParser parser{ expr, 0, true, false };
    double val = parser.parseExpr();
    parser.skipWs();
    if (!parser.ok || !parser.hasOpOrFn || parser.pos != parser.s.size()) return out;

    std::wstring fmt = detail::FormatNumberW(val);
    if (fmt.empty()) return out;

    out.valid = true;
    out.isMath = true;
    out.badge = L"MATH";
    out.title = fmt;
    out.subtitle = expr + L" = " + fmt + L"  |  Click to copy";
    out.copyText = fmt;
    return out;
}

inline SpotlightInstantAnswer FetchQuickAnswer(const std::wstring& raw) {
    SpotlightInstantAnswer out;
    std::wstring trimmed = detail::TrimStrW(raw);
    if (trimmed.size() < 2 || trimmed.size() > 140) return out;
    if (trimmed.find(L"://") != std::wstring::npos || trimmed.find(L'.') != std::wstring::npos) return out;

    std::wstring low = detail::ToLowerStrW(trimmed);

    // Strip optional conversational prefixes so we look up the actual concept/subject
    // (e.g. "what is love" -> "love", "who is twice" -> "twice", "define empathy" -> "empathy")
    bool explicitDefine = false;
    bool strippedPrefix = false;
    std::wstring subject = trimmed;

    auto stripLeading = [&](const wchar_t* prefix, bool isDef) {
        size_t len = wcslen(prefix);
        if (low.size() > len && low.rfind(prefix, 0) == 0) {
            subject = detail::TrimStrW(trimmed.substr(len));
            strippedPrefix = true;
            if (isDef) explicitDefine = true;
            return true;
        }
        return false;
    };

    if (!stripLeading(L"define ", true) &&
        !stripLeading(L"definition of ", true) &&
        !stripLeading(L"meaning of ", true) &&
        !stripLeading(L"what is ", true) &&
        !stripLeading(L"what's ", true) &&
        !stripLeading(L"whats ", true) &&
        !stripLeading(L"what are ", true) &&
        !stripLeading(L"who is ", false) &&
        !stripLeading(L"who was ", false) &&
        !stripLeading(L"where is ", false)) {
        if (low.size() > 11 && low.compare(low.size() - 11, 11, L" definition") == 0) {
            subject = detail::TrimStrW(trimmed.substr(0, trimmed.size() - 11));
            explicitDefine = true;
            strippedPrefix = true;
        } else if (low.size() > 8 && low.compare(low.size() - 8, 8, L" meaning") == 0) {
            subject = detail::TrimStrW(trimmed.substr(0, trimmed.size() - 8));
            explicitDefine = true;
            strippedPrefix = true;
        }
    }

    while (!subject.empty() && (subject.back() == L'?' || subject.back() == L'.')) subject.pop_back();
    if (strippedPrefix) {
        std::wstring subLow = detail::ToLowerStrW(subject);
        if (subLow.rfind(L"a ", 0) == 0) subject = subject.substr(2);
        else if (subLow.rfind(L"an ", 0) == 0) subject = subject.substr(3);
        else if (subLow.rfind(L"the ", 0) == 0) subject = subject.substr(4);
    }
    subject = detail::TrimStrW(subject);
    if (subject.size() < 2) return out;

    auto tryDictionary = [&](const std::wstring& wordRaw) -> bool {
        std::wstring w = detail::ToLowerStrW(wordRaw);
        if (w.empty() || w.find(L' ') != std::wstring::npos || w.size() > 40) return false;
        for (wchar_t ch : w) {
            if (!iswalpha(ch) && ch != L'-') return false;
        }
        std::string body;
        std::wstring url = L"https://api.dictionaryapi.dev/api/v2/entries/en/" + detail::UrlEncodeUtf8W(w);
        if (DownloadUrlBytes(url, body) && !body.empty() && body[0] == '[') {
            std::wstring word = detail::ExtractJsonStringField(body, "word");
            std::wstring pos = detail::ExtractJsonStringField(body, "partOfSpeech");
            std::wstring def = detail::ExtractJsonStringField(body, "definition");
            if (!def.empty()) {
                out.valid = true;
                out.isMath = false;
                out.badge = L"DEFINE";
                out.title = (word.empty() ? w : word) + (pos.empty() ? L"" : (L" (" + pos + L")"));
                out.subtitle = def;
                out.copyText = def;
                return true;
            }
        }
        return false;
    };

    auto tryDuckDuckGo = [&](const std::wstring& q) -> bool {
        std::string body;
        std::wstring ddgUrl = L"https://api.duckduckgo.com/?q=" + detail::UrlEncodeUtf8W(q) + L"&format=json&no_html=1&skip_disambig=1";
        if (DownloadUrlBytes(ddgUrl, body) && !body.empty()) {
            std::wstring ans = detail::ExtractJsonStringField(body, "Answer");
            std::wstring absTxt = detail::ExtractJsonStringField(body, "AbstractText");
            std::wstring defTxt = detail::ExtractJsonStringField(body, "Definition");
            std::wstring heading = detail::ExtractJsonStringField(body, "Heading");
            std::wstring best = !ans.empty() ? ans : (!absTxt.empty() ? absTxt : defTxt);
            if (!best.empty()) {
                if (best.size() > 220) best = best.substr(0, 217) + L"...";
                out.valid = true;
                out.isMath = false;
                out.badge = L"ANSWER";
                out.title = !heading.empty() ? heading : (!ans.empty() ? ans : q);
                out.subtitle = best;
                out.copyText = best;
                return true;
            }
        }
        return false;
    };

    auto tryWikipedia = [&](const std::wstring& topic) -> bool {
        if (topic.empty() || topic.size() > 64) return false;
        std::wstring slug = topic;
        for (auto& ch : slug) if (ch == L' ') ch = L'_';
        std::string body;
        std::wstring wikiUrl = L"https://en.wikipedia.org/api/rest_v1/page/summary/" + detail::UrlEncodeUtf8W(slug);
        if (DownloadUrlBytes(wikiUrl, body) && !body.empty()) {
            std::wstring pageType = detail::ExtractJsonStringField(body, "type");
            if (pageType == L"disambiguation" || pageType == L"https://mediawiki.org/wiki/HyperSwitch/errors/not_found") {
                return false;
            }
            std::wstring wTitle = detail::ExtractJsonStringField(body, "title");
            std::wstring extract = detail::ExtractJsonStringField(body, "extract");
            if (!extract.empty()) {
                if (extract.size() > 220) extract = extract.substr(0, 217) + L"...";
                out.valid = true;
                out.isMath = false;
                out.badge = L"ANSWER";
                out.title = wTitle.empty() ? topic : wTitle;
                out.subtitle = extract;
                out.copyText = extract;
                return true;
            }
        }
        return false;
    };

    // 1. If user explicitly asked for a definition ("define X", "what is X"), try Dictionary first for single words
    if (explicitDefine && tryDictionary(subject)) return out;

    // 2. Try DuckDuckGo Instant Answer for any query (using stripped subject if "what is / who is", else full query)
    std::wstring ddgQuery = strippedPrefix ? subject : trimmed;
    if (tryDuckDuckGo(ddgQuery)) return out;

    // 3. Fallback: Wikipedia summary for the subject (works for any person, band, concept, place, game, etc.)
    if (tryWikipedia(subject)) return out;

    // 4. Final fallback: single-word dictionary definition even without typing "define"
    if (!explicitDefine && tryDictionary(subject)) return out;

    return out;
}

} // namespace nanami
