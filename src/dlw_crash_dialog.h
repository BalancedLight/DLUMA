#ifndef DLW_CRASH_DIALOG_H
#define DLW_CRASH_DIALOG_H

typedef struct DlumaCrashDialog {
    const WCHAR *title, *heading, *report;
    const WCHAR *log_label, *dump_label;
    const WCHAR *log_dir, *dump_dir;
} DlumaCrashDialog;

/* Reporter thread only; FALSE leaves the original message box available. */
int dluma_crash_dialog_show(void *module, const DlumaCrashDialog *content);

#endif
