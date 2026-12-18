#include "../src/core/dlw_ui_text_format.h"
#include <stdio.h>
#include <string.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "check failed at line %d\n", __LINE__); return 1; } } while (0)

int main(void)
{
    char out[128];
    unsigned int length;
    dluma_ui_wrap_text_columns("abcdef", 0, 3, out, sizeof(out));
    CHECK(strcmp(out, "abc\ndef") == 0);
    dluma_ui_wrap_text_columns("ab\r\ncd", 0, 4, out, sizeof(out));
    CHECK(strcmp(out, "ab\ncd") == 0);
    dluma_ui_wrap_text_columns("a\xE2\x82\xAC" "b", 0, 3, out, sizeof(out));
    CHECK(strcmp(out, "a\xE2\x82\xAC\nb") == 0);
    dluma_ui_wrap_text_columns("a\xE2\x82\xAC", 0, 4, out, 4);
    CHECK(strcmp(out, "a") == 0); /* Never emit part of a multi-byte sequence. */
    dluma_ui_wrap_text_columns("\xE2" "abc", 0, 2, out, sizeof(out));
    CHECK(strcmp(out, "\xE2" "a\nbc") == 0);
    dluma_ui_wrap_text_columns("abc/def", 1, 4, out, sizeof(out));
    CHECK(strcmp(out, "abc/\ndef") == 0);
    dluma_ui_wrap_text_columns("abcdef", 0, 3, out, 4);
    CHECK(strcmp(out, "abc") == 0);
    out[0] = 0; length = 0;
    CHECK(dluma_ui_mod_details_append_hash("0123456789abcdef0123456789abcdefAB", out, sizeof(out), &length));
    CHECK(strcmp(out, "0123456789abcdef0123456789abcdef\nAB") == 0);
    dluma_ui_format_fingerprint_pair("abc", "def", "Permisos", "Autorizacion", out, sizeof(out));
    CHECK(strcmp(out, "Permisos\nabc\n\nAutorizacion\ndef") == 0);
    dluma_ui_format_fingerprint_pair("abc", "", "P", "A", out, sizeof(out));
    CHECK(strcmp(out, "P\nabc") == 0);
    dluma_ui_format_fingerprint_pair("", "def", "P", "A", out, sizeof(out));
    CHECK(strcmp(out, "A\ndef") == 0);
    dluma_ui_format_fingerprint_pair(0, 0, "P", "A", out, sizeof(out));
    CHECK(strcmp(out, "") == 0);
    dluma_ui_format_fingerprint_pair("abcdef", "", "P", "A", out, 5);
    CHECK(strcmp(out, "P\nab") == 0);
    out[0] = 'X';
    dluma_ui_wrap_text_columns("abc", 0, 3, out, 0);
    CHECK(out[0] == 'X');
    dluma_ui_format_fingerprint_pair("a", "b", "P", "A", out, 0);
    CHECK(out[0] == 'X');
    dluma_ui_format_fingerprint_pair("a", "b", "P", "A", out, 1);
    CHECK(out[0] == 0);
    puts("UI text formatting passed");
    return 0;
}
