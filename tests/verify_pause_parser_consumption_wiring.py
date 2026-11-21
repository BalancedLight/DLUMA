from pathlib import Path
r=Path('src/fixes/custom_map_asset_isolation')
s=(r/'CustomMapAssetIsolationFix.cpp').read_text();start=s.index('unsigned char __fastcall HookXuiXmlLoad(');f=s[start:s.index('\n}',start)]
assert f.count('g_original_xui_xml_load(')==1
assert 'input_scope.tracked?&input_scope.frame:nullptr' in f
assert f.index('pause.Complete(result!=0)')<f.index('input_scope.Finish')
a=(r/'NativePauseXuiIntegration.inl').read_text()
assert 'PauseXuiPreload(){previous=g_pause_load_binding;g_pause_load_binding=nullptr;}' in a
assert 'frame->incomplete_input=true' in a
assert 'if(explicit_provider || !g_xui_input_frame_count' in a
assert 'RecordMatchingOpen(*binding,ValidatePauseGeneratedOpen(' in a
assert 'if(!preflight||!binding.observed||binding.rejected)' in a
assert 'binding.observed=false;binding.parser=true;selected=true' in a
print('parser wiring contract: exact tracked frame, inherited binding suppression, preflight reset, conflicting provider rejection, completion gate before Finish, no parser retry passed')
