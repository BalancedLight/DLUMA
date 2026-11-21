from pathlib import Path
source=Path('src/dlw_restart_native.inl').read_text()
s=Path('tests/popup_reentry_template.c').read_text()
def function(text,marker):
 start=text.index(marker);a=text.index('{',start);depth=1;b=a+1
 while depth:
  depth+=(text[b]=='{')-(text[b]=='}');b+=1
 return start,b
start,end=function(s,'static ULONG_PTR dluma_ui_restart_response(')
a,b=function(source,'static ULONG_PTR dluma_ui_restart_response(')
s=s[:start]+source[a:b]+s[end:]
a=source.index('        g_dluma_restart_exit.queued=0;',source.index('static void dluma_ui_restart_tick'))
b=source.index('        return;',a)
start,end=function(s,'static void exercise(')
s=s[:start]+'static void exercise(void *owner,unsigned operation){\n void *dialog=0; int title=0,question=0,ok=0,empty=0;\n'+source[a:b]+'\n}'+s[end:]
Path('tests/popup_reentry_generated.c').write_text(s)
print('Generated regression from current production response and post-Show bookkeeping')
