from pathlib import Path
s=Path('src/fixes/custom_map_asset_isolation/CustomMapAssetIsolationFix.cpp').read_text()
a=s.index('unsigned char __fastcall HookXuiXmlLoad('); b=s.index('\n}',a); f=s[a:b]
assert f.count('g_original_xui_xml_load(')==1
assert 'pause.Select(DocumentXmlInput(manager,path),input_scope.tracked?&input_scope.frame:nullptr)' in f
assert f.index('XuiContentLoadScope')<f.index('PauseXuiPreload')<f.index('input_scope.Finish')
i=Path('src/fixes/custom_map_asset_isolation/NativePauseXuiIntegration.inl').read_text()
assert 'HookFsOpen(logical,0,0)' in i and 'CloseNativeOwned' in i
assert 'after.generation==before.generation' in i
print('preload wiring contract: single original invocation, HUD adapter retained, same load scope, VFS source and independent close passed')
