#ifndef VITTE_DIAGNOSTIC_JSON_UTF8_H
#define VITTE_DIAGNOSTIC_JSON_UTF8_H

#include <stddef.h>

/* Return the length of one strict UTF-8 scalar, or zero for malformed input. */
static size_t
vitte_diagnostic_json_utf8_sequence_length(
    const unsigned char *text
)
{
    unsigned char first;
    unsigned char second;
    unsigned char third;
    unsigned char fourth;

    first = text[0];
    if (first < 0x80u) {
        return 1u;
    }
    second = text[1];
    if (first >= 0xc2u && first <= 0xdfu) {
        return second >= 0x80u && second <= 0xbfu ? 2u : 0u;
    }
    if (first >= 0xe0u && first <= 0xefu) {
        if (second == 0u || text[2] == 0u) {
            return 0u;
        }
        third = text[2];
        if (third < 0x80u || third > 0xbfu ||
            (first == 0xe0u && (second < 0xa0u || second > 0xbfu)) ||
            (first == 0xedu && (second < 0x80u || second > 0x9fu)) ||
            (first != 0xe0u && first != 0xedu &&
             (second < 0x80u || second > 0xbfu))) {
            return 0u;
        }
        return 3u;
    }
    if (first >= 0xf0u && first <= 0xf4u) {
        if (second == 0u || text[2] == 0u || text[3] == 0u) {
            return 0u;
        }
        third = text[2];
        fourth = text[3];
        if (third < 0x80u || third > 0xbfu ||
            fourth < 0x80u || fourth > 0xbfu ||
            (first == 0xf0u && (second < 0x90u || second > 0xbfu)) ||
            (first == 0xf4u && (second < 0x80u || second > 0x8fu)) ||
            (first != 0xf0u && first != 0xf4u &&
             (second < 0x80u || second > 0xbfu))) {
            return 0u;
        }
        return 4u;
    }
    return 0u;
}

#endif
