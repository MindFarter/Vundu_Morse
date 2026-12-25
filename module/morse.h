#pragma once

// International Morse for the 16 hex characters. Returns "" for anything else.
inline const char* morseFor(char hex) {
    static const char* const kDigits[] = {"-----", ".----", "..---", "...--", "....-",
                                          ".....", "-....", "--...", "---..", "----."};
    static const char* const kLetters[] = {".-", "-...", "-.-.", "-..", ".", "..-."};
    if (hex >= '0' && hex <= '9') return kDigits[hex - '0'];
    if (hex >= 'A' && hex <= 'F') return kLetters[hex - 'A'];
    return "";
}
