from pathlib import Path
s=Path('src/dlw_restart_native.inl').read_text();w=s[s.index('static void dluma_ui_restart_tick(void *level)'):]
assert w.index('dluma_restart_admission_enter')<w.index('dluma_ui_restart_tick_body')<w.index('__finally')<w.index('dluma_restart_admission_leave')
u=Path('src/dlw_ui.c').read_text();start=u.index('static void dluma_ui_restore_registry_hooks_now(void)\n{');u=u[start:]
assert u.index('dluma_restart_admission_close')<u.index('g_dluma_restart_delivery.pending')<u.index('DLUMA_UI_RESTORE_WORKSHOP_WRAPPERS()')
assert 'g_dluma_restart_admission =' not in s
print('popup admission wiring: full presenter covered, finally drain, closure before debt check and slot restoration, no gate reopening passed')
