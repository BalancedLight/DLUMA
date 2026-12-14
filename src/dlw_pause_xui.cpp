#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN 1
#endif
#include <windows.h>
#include <objidl.h>
#include <xmllite.h>
#include "dlw_pause_xui.h"
namespace {
const wchar_t* S(const wchar_t*p){return p?p:L"";}
bool Eq(const wchar_t*a,const wchar_t*b){return lstrcmpW(S(a),S(b))==0;}
struct Arena {
 HANDLE heap;SIZE_T used;bool failed;
 Arena():heap(HeapCreate(0,0,0)),used(0),failed(false){}
 ~Arena(){if(heap)HeapDestroy(heap);}
 void* Alloc(SIZE_T n){if(!heap||n>64U*1024U*1024U-used){failed=true;return nullptr;}void*p=HeapAlloc(heap,HEAP_ZERO_MEMORY,n);if(!p)failed=true;else used+=n;return p;}
 const wchar_t* Copy(const wchar_t*p,UINT n){auto*q=static_cast<wchar_t*>(Alloc((static_cast<SIZE_T>(n)+1)*sizeof(wchar_t)));if(q&&p)CopyMemory(q,p,n*sizeof(wchar_t));return q?q:L"";}
};
struct Attr {const wchar_t*prefix,*name,*uri,*value;Attr*next;};
struct Node {XmlNodeType type;const wchar_t*prefix,*name,*uri,*text,*cache;Attr*attrs;Node*parent,*first,*last,*next;};
struct Api {
 HMODULE xml,shl;
 HRESULT(WINAPI* reader)(REFIID,void**,IMalloc*);
 HRESULT(WINAPI* writer)(REFIID,void**,IMalloc*);
 IStream*(WINAPI* stream)(const BYTE*,UINT);
 Api():xml(nullptr),shl(nullptr),reader(nullptr),writer(nullptr),stream(nullptr){}
 ~Api(){if(xml)FreeLibrary(xml);if(shl)FreeLibrary(shl);}
 bool Init(){xml=LoadLibraryExW(L"xmllite.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);shl=LoadLibraryExW(L"shlwapi.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);if(!xml||!shl)return false;
 reader=reinterpret_cast<decltype(reader)>(GetProcAddress(xml,"CreateXmlReader"));writer=reinterpret_cast<decltype(writer)>(GetProcAddress(xml,"CreateXmlWriter"));stream=reinterpret_cast<decltype(stream)>(GetProcAddress(shl,"SHCreateMemStream"));return reader&&writer&&stream;}
};
template<class T>struct Com{T*p;Com():p(nullptr){}~Com(){if(p)p->Release();}T*operator->(){return p;}};
const wchar_t* Get(Arena&a,IXmlReader*r,int field){const wchar_t*p=nullptr;UINT n=0;HRESULT h=E_FAIL;
 switch(field){case 0:h=r->GetPrefix(&p,&n);break;case 1:h=r->GetLocalName(&p,&n);break;case 2:h=r->GetNamespaceUri(&p,&n);break;default:h=r->GetValue(&p,&n);break;}return SUCCEEDED(h)&&p?a.Copy(p,n):L"";}
void Append(Node*p,Node*n){n->parent=p;if(p->last)p->last->next=n;else p->first=n;p->last=n;}
Node* New(Arena&a,XmlNodeType type,const wchar_t*name=nullptr){auto*n=static_cast<Node*>(a.Alloc(sizeof(Node)));if(n){n->type=type;n->name=name;}return n;}
bool Parse(Api&api,Arena&a,const void*bytes,uint32_t size,Node&doc){
 Com<IStream>in;in.p=api.stream(static_cast<const BYTE*>(bytes),size);Com<IXmlReader>r;
 if(!in.p||FAILED(api.reader(__uuidof(IXmlReader),reinterpret_cast<void**>(&r.p),nullptr))||FAILED(r->SetInput(in.p)))return false;
 if(FAILED(r->SetProperty(XmlReaderProperty_DtdProcessing,DtdProcessing_Prohibit)))return false;
 Node*current=&doc;XmlNodeType type;unsigned nodes=0,depth=0,roots=0;HRESULT hr;
 while((hr=r->Read(&type))==S_OK){
  if(++nodes>262144||a.failed)return false;
  if(type==XmlNodeType_XmlDeclaration)continue;
  if(type==XmlNodeType_EndElement){if(!current->parent||!depth)return false;current=current->parent;--depth;continue;}
  if(type!=XmlNodeType_Element&&type!=XmlNodeType_Text&&type!=XmlNodeType_Whitespace&&type!=XmlNodeType_CDATA&&type!=XmlNodeType_Comment&&type!=XmlNodeType_ProcessingInstruction)return false;
  Node*n=New(a,type);if(!n)return false;n->prefix=Get(a,r.p,0);n->name=Get(a,r.p,1);n->uri=Get(a,r.p,2);n->text=Get(a,r.p,3);bool empty=true;
  if(type==XmlNodeType_Element){if(current==&doc&&++roots>1)return false;empty=r->IsEmptyElement()!=FALSE;Attr**tail=&n->attrs;
   if(r->MoveToFirstAttribute()==S_OK){do{auto*v=static_cast<Attr*>(a.Alloc(sizeof(Attr)));if(!v)return false;v->prefix=Get(a,r.p,0);v->name=Get(a,r.p,1);v->uri=Get(a,r.p,2);v->value=Get(a,r.p,3);*tail=v;tail=&v->next;}while(r->MoveToNextAttribute()==S_OK);r->MoveToElement();}}
  Append(current,n);if(type==XmlNodeType_Element&&!empty){if(++depth>256)return false;current=n;}
 }
 return hr==S_FALSE&&depth==0&&roots==1&&!a.failed;
}
Node* Child(Node*n,const wchar_t*name){if(n)for(auto*c=n->first;c;c=c->next)if(c->type==XmlNodeType_Element&&Eq(c->name,name)&&!*S(c->uri))return c;return nullptr;}
const wchar_t* Text(Arena&a,Node*n){if(!n)return L"";if(n->cache)return n->cache;SIZE_T count=0;for(auto*c=n->first;c;c=c->next)if(c->type==XmlNodeType_Text||c->type==XmlNodeType_CDATA)count+=lstrlenW(S(c->text));auto*p=static_cast<wchar_t*>(a.Alloc((count+1)*sizeof(wchar_t)));if(!p)return L"";SIZE_T at=0;for(auto*c=n->first;c;c=c->next)if(c->type==XmlNodeType_Text||c->type==XmlNodeType_CDATA){auto len=lstrlenW(S(c->text));CopyMemory(p+at,S(c->text),len*sizeof(wchar_t));at+=len;}n->cache=p;return p;}
const wchar_t* Value(Arena&a,Node*n,const wchar_t*key){return Text(a,Child(Child(n,L"Properties"),key));}
bool Put(Arena&a,Node*n,const wchar_t*key,const wchar_t*text){Node*p=Child(n,L"Properties");if(!p){p=New(a,XmlNodeType_Element,L"Properties");if(!p)return false;Append(n,p);}Node*v=Child(p,key);if(!v){v=New(a,XmlNodeType_Element,key);if(!v)return false;Append(p,v);}Node*t=New(a,XmlNodeType_Text);if(!t)return false;t->text=text;v->first=v->last=nullptr;v->cache=nullptr;Append(v,t);return true;}
Node* Clone(Arena&a,Node*n){Node*c=New(a,n->type,n->name);if(!c)return nullptr;c->prefix=n->prefix;c->uri=n->uri;c->text=n->text;c->attrs=n->attrs;for(auto*x=n->first;x;x=x->next){auto*y=Clone(a,x);if(!y)return nullptr;Append(c,y);}return c;}
bool PathEquals(Arena&a,Node*n,const wchar_t*path){const wchar_t*ids[257];unsigned count=0;for(;n;n=n->parent){auto*id=Value(a,n,L"Id");if(*id){if(count==257)return false;ids[count++]=id;}}const wchar_t*p=path;while(count){auto*id=ids[--count];while(*id&&*p&&*id==*p){++id;++p;}if(*id)return false;if(count){if(*p++!=L'/')return false;}}return !*p;}
struct MenuEntry {const wchar_t* anchor;const wchar_t* id;const wchar_t* screen;const wchar_t* label;};
const MenuEntry mods={L"B_Options",L"B_DLUMAPauseMods",L"MenuDLUMAMods.xui",L"&DLUMA_Menu_Mods&"};
const MenuEntry settings={L"B_Video",L"B_DLUMALoaderSettings",L"MenuDLUMALoaderSettings.xui",L"&DLUMA_Menu_ModLoader&"};
struct Search {Node* anchor;unsigned matches,existing;bool conflict;};
void Find(Arena& a,Node* node,const wchar_t* path,const MenuEntry& entry,Search& result){
 if(node->type==XmlNodeType_Element){
  const auto* id=Value(a,node,L"Id");
  if(Eq(id,entry.id)){
   ++result.existing;
   if(!Eq(Value(a,node,L"PressPath"),entry.screen))result.conflict=true;
  }
  if(*id&&(path&&*path?PathEquals(a,node,path):Eq(id,entry.anchor))){
   result.anchor=node;++result.matches;
  }
 }
 for(auto* child=node->first;child;child=child->next)Find(a,child,path,entry,result);
}
int Transform(Arena& a,Node& doc,const wchar_t* path,const MenuEntry& entry){
 Search s={};Find(a,&doc,path,entry,s);
 if(a.failed||s.conflict||s.existing>1)return 0;
 if(s.existing==1)return 2;
 Node* anchor=s.anchor;
 if(s.matches!=1||!anchor||!anchor->parent||!Eq(Value(a,anchor->parent,L"ClassOverride"),L"UIStackPanel"))return 0;
 if(*S(anchor->uri)||(!Eq(anchor->name,L"UINaviButton")&&!Eq(anchor->name,L"XuiNavButton")&&!Eq(anchor->name,L"XuiButton")&&!Eq(anchor->name,L"AdvButton")))return 0;
 for(auto*c=anchor->first;c;c=c->next)if(c->type==XmlNodeType_Element&&!Eq(c->name,L"Properties"))return 0;
 Node*parent=anchor->parent;auto*anchor_id=Value(a,anchor,L"Id");auto*down=Value(a,anchor,L"NavDown");auto*tab=Value(a,anchor,L"NavTabForward");
 static const wchar_t*styles[]={L"Width",L"Height",L"Position",L"ClassOverride",L"Visual",L"MarginBottom",L"MarginTop",L"MarginLeft",L"MarginRight",L"AutoAdjustWidth",L"AdjustToLeft",L"AdjustToRight",L"WidthAdjust",L"Font",L"FontSize",L"TextColor",L"Pivot",L"Rotation",L"Scale"};
 Node*n=New(a,XmlNodeType_Element,Eq(anchor->name,L"AdvButton")?L"UINaviButton":anchor->name),*p=New(a,XmlNodeType_Element,L"Properties");
 if(!n||!p)return 0;
 Append(n,p);auto*source=Child(anchor,L"Properties");if(!source)return 0;
 for(auto*c=source->first;c;c=c->next)if(c->type==XmlNodeType_Element){for(auto*style:styles)if(Eq(c->name,style)){auto*copy=Clone(a,c);if(!copy)return 0;Append(p,copy);break;}}
 if(!Put(a,n,L"Id",entry.id)||!Put(a,n,L"Text",entry.label)||!Put(a,n,L"PressPath",entry.screen)||!Put(a,n,L"NavUp",anchor_id)||!Put(a,n,L"NavTabBackward",anchor_id))return 0;
 if((*down&&!Put(a,n,L"NavDown",down))||(*tab&&!Put(a,n,L"NavTabForward",tab)))return 0;
 unsigned index=0,at=0,successor=0,count=0;Node*previous=nullptr,*before_anchor=nullptr;
 for(auto*c=parent->first;c;c=c->next,++index){if(c==anchor){at=index;before_anchor=previous;}if(*down&&Eq(Value(a,c,L"Id"),down)){successor=index;++count;}previous=c;}
 n->parent=parent;
 if(count==1&&successor<at){n->next=anchor;if(before_anchor)before_anchor->next=n;else parent->first=n;}
 else{n->next=anchor->next;anchor->next=n;if(parent->last==anchor)parent->last=n;}
 if(!Put(a,anchor,L"NavDown",entry.id)||!Put(a,anchor,L"NavTabForward",entry.id))return 0;
 for(auto*c=parent->first;c;c=c->next){if(c==n)continue;if(Eq(Value(a,c,L"Id"),down)&&Eq(Value(a,c,L"NavUp"),anchor_id)&&!Put(a,c,L"NavUp",entry.id))return 0;if(Eq(Value(a,c,L"Id"),tab)&&Eq(Value(a,c,L"NavTabBackward"),anchor_id)&&!Put(a,c,L"NavTabBackward",entry.id))return 0;}
 return a.failed?0:1;
}
bool Write(IXmlWriter*w,const Node&n){HRESULT h=S_OK;switch(n.type){
 case XmlNodeType_Element:
  h=w->WriteStartElement(*S(n.prefix)?n.prefix:nullptr,n.name,*S(n.uri)?n.uri:nullptr);if(FAILED(h))return false;
  for(auto*a=n.attrs;a;a=a->next)if(FAILED(w->WriteAttributeString(*S(a->prefix)?a->prefix:nullptr,a->name,*S(a->uri)?a->uri:nullptr,a->value)))return false;
  for(auto*c=n.first;c;c=c->next)if(!Write(w,*c))return false;return SUCCEEDED(w->WriteFullEndElement());
 case XmlNodeType_Text:h=w->WriteString(S(n.text));break;
 case XmlNodeType_Whitespace:h=w->WriteWhitespace(S(n.text));break;
 case XmlNodeType_CDATA:h=w->WriteCData(S(n.text));break;
 case XmlNodeType_Comment:h=w->WriteComment(S(n.text));break;
 case XmlNodeType_ProcessingInstruction:h=w->WriteProcessingInstruction(n.name,S(n.text));break;
 default:for(auto*c=n.first;c;c=c->next)if(!Write(w,*c))return false;break;
 }return SUCCEEDED(h);}
}
static int Augment(const MenuEntry& entry,const void*bytes,uint32_t size,const wchar_t*anchor,void**out,uint32_t*out_size){
 if(out)*out=nullptr;if(out_size)*out_size=0;if(!bytes||!size||size>8U*1024U*1024U||!out||!out_size)return 0;
 Api api;if(!api.Init())return 0;Arena arena;Node doc={};if(!Parse(api,arena,bytes,size,doc))return 0;int result=Transform(arena,doc,anchor,entry);if(!result)return 0;
 if(result==2){void*copy=HeapAlloc(GetProcessHeap(),0,static_cast<SIZE_T>(size)+1);if(!copy)return 0;CopyMemory(copy,bytes,size);static_cast<char*>(copy)[size]=0;*out=copy;*out_size=size;return 2;}
 Com<IStream>stream;stream.p=api.stream(nullptr,0);Com<IXmlWriter>writer;if(!stream.p||FAILED(api.writer(__uuidof(IXmlWriter),reinterpret_cast<void**>(&writer.p),nullptr))||FAILED(writer->SetOutput(stream.p)))return 0;
 if(!Write(writer.p,doc)||FAILED(writer->Flush()))return 0;STATSTG stat={};if(FAILED(stream->Stat(&stat,STATFLAG_NONAME))||stat.cbSize.QuadPart>16U*1024U*1024U)return 0;
 auto length=static_cast<ULONG>(stat.cbSize.QuadPart);void*memory=HeapAlloc(GetProcessHeap(),0,length+1);if(!memory)return 0;LARGE_INTEGER zero={};ULONG read=0;
 if(FAILED(stream->Seek(zero,STREAM_SEEK_SET,nullptr))||FAILED(stream->Read(memory,length,&read))||read!=length){HeapFree(GetProcessHeap(),0,memory);return 0;}
 static_cast<char*>(memory)[length]=0;*out=memory;*out_size=length;return result;
}
extern "C" int dluma_pause_xui_augment(const void*b,uint32_t size,const wchar_t*anchor,void**out,uint32_t*out_size){return Augment(mods,b,size,anchor,out,out_size);}
extern "C" int dluma_pause_options_xui_augment(const void*b,uint32_t size,void**out,uint32_t*out_size){return Augment(settings,b,size,nullptr,out,out_size);}
extern "C" void dluma_pause_xui_free(void*p){if(p)HeapFree(GetProcessHeap(),0,p);}
