from pathlib import Path
r=Path('src/dlw_restart_native.inl').read_text();p=Path('src/fixes/custom_map_asset_isolation/NativePauseXuiIntegration.inl').read_text()
assert 'emitted>=32' in r
for reason in ['exit_not_ready','registry_unavailable','admission_closed','nested_screen_visible','no_visible_destination','owner_vtable_or_modal_slots','existing_modal_links']:
 assert reason in r
for reason in ['pause_xml_coordinator_seen','untracked_or_wrong_frame','filesystem_not_ready','source_observation_missing_or_stale','source_transform_or_cache_fallback','load_binding_refused','generated_preflight_refused']:
 assert reason in p
assert 'static volatile LONG emitted[16]' in p
assert 'g_pause_load_binding=nullptr;binding.active=false;return input;' in p
assert 'if(!actual||!actual->load.active' in p
assert 'dluma_restart_admission_enter' in r and 'dluma_restart_admission_leave' in r
print('live diagnostics coverage/bounds/original-input fallback and admission guards passed')

u=Path('src/dlw_ui.c').read_text();d=Path('src/fixes/custom_map_asset_isolation/NativeXuiDocumentIntegration.inl').read_text()
for reason in ['caller_tick_entered','caller_presenter_entered','caller_snapshot_unavailable','caller_not_authoritative','restart_notice_cancelled','owner_generation_changed','pending_reverted']:
 assert reason in u
assert u.index('"restart_notice_cancelled"',u.index('static void dluma_ui_game_thread_tick_impl(unsigned int tick_source)\n{')) < u.index('(void)dluma_restart_exit_ready',u.index('static void dluma_ui_game_thread_tick_impl(unsigned int tick_source)\n{'))
assert 'PauseDiagnosticCompiled(manager,screen)' in d and 'compiled_attempt' in d
assert 'PauseDiagnosticRoute(input,1)' in p
assert 'static volatile LONG emitted[4]' in d
print('caller cancellation before mutation and bounded compiled/XML route diagnostics passed')

assert 'MenuOptionsInGame.xui' in d
assert 'const bool pause=PauseDiagnosticName(logical);' in p
