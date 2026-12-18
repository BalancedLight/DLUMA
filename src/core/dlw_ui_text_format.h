#ifndef DLW_UI_TEXT_FORMAT_H
#define DLW_UI_TEXT_FORMAT_H

#ifdef __cplusplus
extern "C" {
#endif

int dluma_ui_mod_details_append_hash(const char *hash, char *out,
    unsigned int capacity, unsigned int *length);
void dluma_ui_format_fingerprint_pair(
    const char *permissions, const char *approval,
    const char *permissions_label, const char *approval_label,
    char *out, unsigned int capacity);
void dluma_ui_wrap_text_columns(const char *source, int path_mode,
    unsigned int maximum_columns, char *out, unsigned int capacity);

#ifdef __cplusplus
}
#endif
#endif
