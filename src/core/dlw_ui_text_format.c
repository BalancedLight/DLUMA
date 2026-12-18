#include "dlw_ui_text_format.h"

static int dluma_ui_mod_details_append_bytes(
    char *out, unsigned int capacity, unsigned int *length,
    const char *source, unsigned int byte_count)
{
    unsigned int index;
    if (!out || !capacity || !length || !source ||
        *length >= capacity ||
        byte_count >= capacity - *length)
        return 0;
    for (index = 0; index < byte_count; ++index)
        out[(*length)++] = source[index];
    out[*length] = 0;
    return 1;
}

static int dluma_ui_mod_details_append_text(
    char *out, unsigned int capacity, unsigned int *length,
    const char *text)
{
    unsigned int byte_count = 0;
    if (!text)
        return 1;
    while (text[byte_count])
        ++byte_count;
    return dluma_ui_mod_details_append_bytes(
        out, capacity, length, text, byte_count);
}

static unsigned int dluma_ui_mod_details_utf8_sequence(
    const char *source, unsigned int input_index,
    unsigned int *display_columns)
{
    unsigned char lead;
    unsigned int sequence_bytes = 1;
    unsigned int index;
    if (display_columns)
        *display_columns = 1;
    if (!source)
        return 0;
    lead = (unsigned char)source[input_index];
    if ((lead & 0xE0U) == 0xC0U)
        sequence_bytes = 2;
    else if ((lead & 0xF0U) == 0xE0U)
        sequence_bytes = 3;
    else if ((lead & 0xF8U) == 0xF0U)
        sequence_bytes = 4;
    if (sequence_bytes > 1 && display_columns)
        *display_columns = 2;
    for (index = 1; index < sequence_bytes; ++index)
    {
        unsigned char continuation =
            (unsigned char)source[input_index + index];
        if (!continuation ||
            (continuation & 0xC0U) != 0x80U)
        {
            if (display_columns)
                *display_columns = 1;
            return 1;
        }
    }
    return sequence_bytes;
}

void dluma_ui_wrap_text_columns(
    const char *source, int path_mode, unsigned int maximum_columns,
    char *out, unsigned int capacity)
{
    unsigned int input_index = 0;
    unsigned int output_index = 0;
    unsigned int columns = 0;
    if (!out || !capacity) return;
    out[0] = 0;
    if (!source)
        return;
    while (source[input_index])
    {
        unsigned char lead = (unsigned char)source[input_index];
        unsigned int display_columns;
        unsigned int sequence_bytes;
        if (lead == '\r' || lead == '\n')
        {
            if (lead == '\r' && source[input_index + 1U] == '\n')
                ++input_index;
            if (!dluma_ui_mod_details_append_bytes(
                    out, capacity, &output_index, "\n", 1))
                break;
            ++input_index;
            columns = 0;
            continue;
        }
        sequence_bytes = dluma_ui_mod_details_utf8_sequence(
            source, input_index, &display_columns);
        if (columns &&
            columns + display_columns >
                maximum_columns)
        {
            if (!dluma_ui_mod_details_append_bytes(
                    out, capacity, &output_index, "\n", 1))
                break;
            columns = 0;
        }
        if (!dluma_ui_mod_details_append_bytes(
                out, capacity, &output_index,
                source + input_index, sequence_bytes))
            break;
        input_index += sequence_bytes;
        columns += display_columns;
        if (source[input_index] &&
            ((path_mode && (lead == '\\' || lead == '/') &&
              columns >= maximum_columns * 5U / 8U) ||
             (!path_mode && lead == ' ' &&
              columns >= maximum_columns * 3U / 4U)))
        {
            if (!dluma_ui_mod_details_append_bytes(
                    out, capacity, &output_index, "\n", 1))
                break;
            columns = 0;
        }
    }
}

int dluma_ui_mod_details_append_hash(
    const char *hash, char *out, unsigned int capacity,
    unsigned int *length)
{
    unsigned int index = 0;
    if (!hash || !hash[0])
        return 1;
    while (hash[index])
    {
        if (index && (index % 32U) == 0U &&
            !dluma_ui_mod_details_append_bytes(
                out, capacity, length, "\n", 1))
            return 0;
        if (!dluma_ui_mod_details_append_bytes(
                out, capacity, length, hash + index, 1))
            return 0;
        ++index;
    }
    return 1;
}

void dluma_ui_format_fingerprint_pair(
    const char *permissions, const char *approval,
    const char *permissions_label, const char *approval_label,
    char *out, unsigned int capacity)
{
    unsigned int length = 0;
    if (!out || !capacity) return;
    out[0] = 0;
    if (permissions && permissions[0]) {
        (void)dluma_ui_mod_details_append_text(out, capacity, &length, permissions_label);
        (void)dluma_ui_mod_details_append_text(out, capacity, &length, "\n");
        (void)dluma_ui_mod_details_append_hash(permissions, out, capacity, &length);
    }
    if (approval && approval[0]) {
        if (length) (void)dluma_ui_mod_details_append_text(out, capacity, &length, "\n\n");
        (void)dluma_ui_mod_details_append_text(out, capacity, &length, approval_label);
        (void)dluma_ui_mod_details_append_text(out, capacity, &length, "\n");
        (void)dluma_ui_mod_details_append_hash(approval, out, capacity, &length);
    }
}
