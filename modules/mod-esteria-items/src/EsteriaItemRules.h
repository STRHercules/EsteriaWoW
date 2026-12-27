/*
 * What a crafter may write on an item. Kept apart from the packet code so it can be tested on its own.
 */

#ifndef _ESTERIA_ITEM_RULES_H_
#define _ESTERIA_ITEM_RULES_H_

#include "Util.h"
#include <string>
#include <string_view>
#include <vector>

namespace EsteriaItems
{
    constexpr std::size_t MinName = 3;
    constexpr std::size_t MaxName = 32;
    constexpr std::size_t MaxDescription = 120;

    /// Letters, spaces, apostrophes and hyphens. Starts with a letter, no space at the end or twice in a row.
    inline bool IsValidName(std::string_view text)
    {
        std::wstring wide;
        if (!Utf8toWStr(text, wide) || wide.size() < MinName || wide.size() > MaxName ||
            !isExtendedLatinCharacter(wide.front()) || wide.back() == L' ')
            return false;

        wchar_t previous = 0;
        for (wchar_t const letter : wide)
        {
            if (!isExtendedLatinCharacter(letter) && letter != L' ' && letter != L'\'' && letter != L'-')
                return false;
            if (letter == L' ' && previous == L' ')
                return false;
            previous = letter;
        }
        return true;
    }

    /// Latin letters and printable ASCII, without the pipe that starts the client's color and link codes.
    inline bool IsValidDescription(std::string_view text)
    {
        std::wstring wide;
        if (!Utf8toWStr(text, wide) || wide.size() > MaxDescription)
            return false;

        for (wchar_t const letter : wide)
            if (!isExtendedLatinCharacter(letter) && (letter < L' ' || letter > L'~' || letter == L'|'))
                return false;
        return true;
    }

    /// Each word, and all letters run together, so that spacing a word out does not hide it.
    inline std::vector<std::string> WordsToCheck(std::string_view text)
    {
        std::vector<std::string> words(1);
        std::string together;
        for (char const c : text)
        {
            // Bytes over 0x7F belong to an accented letter.
            if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || static_cast<unsigned char>(c) > 0x7F)
            {
                words.back() += c;
                together += c;
            }
            else if (!words.back().empty())
                words.emplace_back();
        }
        if (words.back().empty())
            words.pop_back();
        if (words.size() > 1)
            words.push_back(together);
        return words;
    }
}

#endif
