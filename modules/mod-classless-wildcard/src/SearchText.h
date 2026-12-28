#ifndef CLASSLESS_SEARCH_TEXT_H
#define CLASSLESS_SEARCH_TEXT_H

#include <cwctype>
#include <string>
#include <string_view>

namespace ClasslessWildcard
{
    // A spell description without its color codes (|cAARRGGBB and |r), which would split or join words.
    inline std::string PlainSpellText(std::string_view text)
    {
        std::string out;
        for (std::size_t i = 0; i < text.size(); ++i)
        {
            char const next = i + 1 < text.size() ? text[i + 1] : '\0';
            if (text[i] == '|' && (next == 'c' || next == 'C'))
                i += 9;
            else if (text[i] == '|' && (next == 'r' || next == 'R'))
                ++i;
            else
                out += text[i];
        }
        return out;
    }

    // Whether a word of the text starts with this: "orb" is in "orbs" but not in "absorb".
    inline bool HasWordStart(std::wstring_view text, std::wstring_view word)
    {
        for (std::size_t at = text.find(word); at != std::wstring_view::npos; at = text.find(word, at + 1))
            if (!at || !std::iswalpha(text[at - 1]))
                return true;
        return false;
    }

    // Whether every word of the search is somewhere in the name, or starts a word of the description.
    // "knock back" also finds "knockback". Lowercase, all.
    inline bool MatchesEveryWord(std::wstring_view name, std::wstring_view description, std::wstring_view search)
    {
        std::wstring joined(search);
        std::erase(joined, L' ');
        if (joined.empty() || HasWordStart(description, joined))
            return true;
        while (!search.empty())
        {
            std::size_t const end = search.find(L' ');
            std::wstring_view const word = search.substr(0, end);
            if (!word.empty() && name.find(word) == std::wstring_view::npos && !HasWordStart(description, word))
                return false;
            search.remove_prefix(end == std::wstring_view::npos ? search.size() : end + 1);
        }
        return true;
    }
}

#endif
