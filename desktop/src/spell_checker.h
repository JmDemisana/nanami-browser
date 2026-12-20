#pragma once

#include <windows.h>
#include <spellcheck.h>

#include <cwctype>
#include <string>
#include <vector>

// Native Windows SpellChecker fallback (zero external deps, avoids Edge's proofing popup UI).
class NativeSpellChecker {
public:
    NativeSpellChecker() = default;
    ~NativeSpellChecker() {
        if (m_checker) {
            m_checker->Release();
            m_checker = nullptr;
        }
        if (m_factory) {
            m_factory->Release();
            m_factory = nullptr;
        }
    }

    NativeSpellChecker(const NativeSpellChecker&) = delete;
    NativeSpellChecker& operator=(const NativeSpellChecker&) = delete;

    static bool IsSingleSpellableWord(const std::wstring& s) {
        if (s.size() < 2 || s.size() > 40) return false;
        bool hasAlpha = false;
        for (wchar_t ch : s) {
            if (iswalpha(ch)) {
                hasAlpha = true;
            } else if (ch == L'\'' || ch == L'-' || ch == 0x2019) {
                continue;
            } else {
                return false;
            }
        }
        return hasAlpha;
    }

    // Returns true if the word is misspelled (even if 0 replacement suggestions exist).
    bool GetSuggestionsIfMisspelled(const std::wstring& word, std::vector<std::wstring>& outSuggestions, size_t maxCount = 5) {
        outSuggestions.clear();
        if (!IsSingleSpellableWord(word)) return false;
        if (!EnsureInitialized()) return false;

        IEnumSpellingError* errors = nullptr;
        HRESULT hr = m_checker->Check(word.c_str(), &errors);
        if (FAILED(hr) || !errors) return false;

        ISpellingError* err = nullptr;
        bool misspelled = false;
        if (errors->Next(&err) == S_OK && err) {
            misspelled = true;
            err->Release();
        }
        errors->Release();

        if (!misspelled) return false;

        IEnumString* enumStr = nullptr;
        if (SUCCEEDED(m_checker->Suggest(word.c_str(), &enumStr)) && enumStr) {
            LPOLESTR sug = nullptr;
            ULONG fetched = 0;
            while (outSuggestions.size() < maxCount && enumStr->Next(1, &sug, &fetched) == S_OK && fetched == 1 && sug) {
                outSuggestions.emplace_back(sug);
                CoTaskMemFree(sug);
            }
            enumStr->Release();
        }
        return true;
    }

    void AddToDictionary(const std::wstring& word) {
        if (!IsSingleSpellableWord(word)) return;
        if (!EnsureInitialized()) return;
        m_checker->Add(word.c_str());
    }

    void IgnoreWord(const std::wstring& word) {
        if (!IsSingleSpellableWord(word)) return;
        if (!EnsureInitialized()) return;
        m_checker->Ignore(word.c_str());
    }

private:
    bool EnsureInitialized() {
        if (m_initAttempted) return m_checker != nullptr;
        m_initAttempted = true;

        HRESULT hr = CoCreateInstance(
            __uuidof(SpellCheckerFactory),
            nullptr,
            CLSCTX_INPROC_SERVER,
            __uuidof(ISpellCheckerFactory),
            reinterpret_cast<void**>(&m_factory)
        );
        if (FAILED(hr) || !m_factory) return false;

        wchar_t localeName[LOCALE_NAME_MAX_LENGTH]{};
        if (GetUserDefaultLocaleName(localeName, LOCALE_NAME_MAX_LENGTH) > 0) {
            BOOL supported = FALSE;
            if (SUCCEEDED(m_factory->IsSupported(localeName, &supported)) && supported) {
                m_factory->CreateSpellChecker(localeName, &m_checker);
            }
        }
        if (!m_checker) {
            BOOL supported = FALSE;
            if (SUCCEEDED(m_factory->IsSupported(L"en-US", &supported)) && supported) {
                m_factory->CreateSpellChecker(L"en-US", &m_checker);
            }
        }
        return m_checker != nullptr;
    }

    bool m_initAttempted = false;
    ISpellCheckerFactory* m_factory = nullptr;
    ISpellChecker* m_checker = nullptr;
};
