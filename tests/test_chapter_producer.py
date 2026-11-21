from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]

def test_chapter_observation_waits_for_stock_onenter_return_and_same_generation():
    source=(ROOT/'src/dlw_quest_phase_player.c').read_text()
    hook=source.split('static void __fastcall dluma_qpp_on_enter_hook(void* phase)\n{',1)[1].split('\nint dluma_quest_phase_player_start',1)[0]
    assert hook.index('dluma_qpp_capture_observation(phase, &deferred)') < hook.index('if (original) original(phase);')
    assert hook.index('if (original) original(phase);') < hook.index('deferred.event_value.map_generation == g_dluma_qpp.map_generation')
    assert 'if (original && reached' in hook
    capture=source.split('static int dluma_qpp_capture_observation(',1)[1].split('static void __fastcall dluma_qpp_on_enter_hook',1)[0]
    assert '"dluma.chapters"' in capture and '"save"' in capture
    assert '*deferred = *observation;' in capture and 'return 1;' in capture

def test_chapter_route_is_lazy_and_does_not_shadow_registered_mod():
    source=(ROOT/'src/dlw_quest_phase_player.c').read_text()
    startup=source.split('int dluma_quest_phase_player_start(',1)[1].split('int dluma_quest_phase_player_on_map_generation_changed',1)[0]
    assert 'dluma_chapter_writer_start' not in startup
    transition=source.split('int dluma_quest_phase_player_on_map_generation_changed(',1)[1].split('void dluma_quest_phase_player_game_thread_pump',1)[0]
    assert transition.index('dluma_chapter_writer_set_generation(map_generation)') < transition.index('dluma_quest_phase_load_project_bindings')
    assert 'dluma_chapter_writer_start()' in transition
    assert transition.rindex('dluma_chapter_writer_set_generation(map_generation)') > transition.index('dluma_chapter_writer_start()')
    pump=source.split('void dluma_quest_phase_player_game_thread_pump(',1)[1].split('int dluma_quest_phase_player_register_provider',1)[0]
    assert pump.index('dluma_mod_handler_service_route_is_registered') < pump.index('dluma_chapter_writer_submit')
    assert 'dluma_mod_handler_service_dispatch(' in pump
    assert 'dluma_chapter_context_prepare(' not in pump


def test_chapter_generation_closes_before_map_unload_but_shutdown_drains():
    lua=(ROOT/'src/dlw_lua_runtime.c').read_text()
    context=lua.split('static void dluma_lua_runtime_apply_context(void)',1)[1].split('static ',1)[0]
    assert context.index('dluma_quest_phase_player_invalidate_map()') < context.index('DLUMA_LUA54_EVENT_MAP_UNLOAD')
    assert 'if (!g_dluma.stop_requested)' in context
    assert 'if(!next && !g_dluma.stop_requested) dluma_quest_phase_player_invalidate_map();' in lua
    player=(ROOT/'src/dlw_quest_phase_player.c').read_text()
    invalidate=player.split('void dluma_quest_phase_player_invalidate_map(void)',1)[1].split('void dluma_quest_phase_player_game_thread_pump',1)[0]
    assert 'dluma_chapter_writer_set_generation(0U)' in invalidate
    stop=player.split('int dluma_quest_phase_player_stop(void)',1)[1].split('int dluma_quest_phase_player_started',1)[0]
    assert 'dluma_chapter_writer_stop()' in stop and 'drain_failed_retained' in stop
