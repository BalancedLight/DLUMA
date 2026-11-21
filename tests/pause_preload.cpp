#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "../src/dlw_pause_xui_preload.h"
#include <cassert>
#include <string>
#include <fstream>
#include <iterator>
#include <cstdio>
struct Vfs{std::string stock,custom,options;bool overridden=false,missing=false;int reads=0;};
static int read(void*u,const char*logical,void**out,uint32_t*size){auto&v=*static_cast<Vfs*>(u);const bool options=std::string(logical)=="data/menu/scr/MenuOptionsInGame.xui";assert(options||std::string(logical)=="data/menu/scr/MenuInGame.xui");++v.reads;if(v.missing)return 0;auto&s=options?v.options:(v.overridden?v.custom:v.stock);*size=(uint32_t)s.size();*out=HeapAlloc(GetProcessHeap(),0,*size);assert(*out);CopyMemory(*out,s.data(),*size);return 1;}
extern "C" void dluma_sha256_bytes_hex(const void*,size_t,char*);
static std::string contents(const char*p){std::ifstream f(p,std::ios::binary);return std::string(std::istreambuf_iterator<char>(f),{});}
int main(int argc,char**argv){assert(argc==2);Vfs v;v.stock=contents(argv[1]);assert(!v.stock.empty());v.custom=v.stock;auto pos=v.custom.find("<Id>MenuIngame</Id>");assert(pos!=std::string::npos);v.custom.insert(pos,"<!--custom-map-only-->");char stock[1024],again[1024],custom[1024];
 assert(dluma_pause_xui_prepare("MenuInGame.xui",read,&v,stock,sizeof(stock)));assert(v.reads==1);auto stock_xml=contents(stock);assert(stock_xml.find("MenuDLUMAMods.xui")!=std::string::npos&&stock_xml.find("custom-map-only")==std::string::npos);
 assert(dluma_pause_xui_prepare("data\\menu\\scr\\menuingame.xui",read,&v,again,sizeof(again)));assert(std::string(stock)==again);
 v.overridden=true;assert(dluma_pause_xui_prepare("MenuInGame.xui",read,&v,custom,sizeof(custom)));assert(std::string(stock)!=custom);assert(contents(custom).find("custom-map-only")!=std::string::npos);
 v.overridden=false;assert(dluma_pause_xui_prepare("MenuInGame.xui",read,&v,again,sizeof(again)));assert(std::string(stock)==again);
 DlumaPauseDerivation proof={};char expected[65];
 assert(dluma_pause_xui_prepare_with_receipt("MenuInGame.xui",read,&v,again,sizeof(again),&proof));
 dluma_sha256_bytes_hex(v.stock.data(),v.stock.size(),expected);assert(std::string(expected)==proof.source_sha256&&proof.source_bytes==v.stock.size());
 dluma_sha256_bytes_hex(stock_xml.data(),stock_xml.size(),expected);assert(std::string(expected)==proof.derived_sha256&&proof.derived_bytes==stock_xml.size());
 assert(!dluma_pause_xui_prepare_with_receipt("HUD.xui",read,&v,again,sizeof(again),&proof));assert(!proof.source_bytes&&!proof.derived_bytes&&!proof.source_sha256[0]&&!proof.derived_sha256[0]);
 assert(stock_xml.find("MenuDLUMALoaderSettings.xui")==std::string::npos);
 v.options="<XuiCanvas><AdvGroup><Properties><Id>Buttons</Id><ClassOverride>UIStackPanel</ClassOverride></Properties><UINaviButton><Properties><Id>B_Video</Id><NavDown>Custom</NavDown></Properties></UINaviButton><UINaviButton><Properties><Id>Custom</Id><NavUp>B_Video</NavUp><PressPath>CustomAction.xui</PressPath></Properties></UINaviButton></AdvGroup></XuiCanvas>";
 char opt[1024];assert(dluma_pause_xui_prepare("MenuOptionsInGame.xui",read,&v,opt,sizeof(opt)));
 v.options=contents(opt);
 assert(v.options.find("MenuDLUMALoaderSettings.xui")!=std::string::npos && v.options.find("MenuDLUMAMods.xui")==std::string::npos);
 assert(v.options.find("CustomAction.xui")!=std::string::npos && v.options.find("<NavUp>B_DLUMALoaderSettings</NavUp>")!=std::string::npos);
 assert(!dluma_pause_xui_prepare("MenuOptionsInGame.xui",read,&v,opt,sizeof(opt)));
 int reads=v.reads;assert(!dluma_pause_xui_prepare("HUD.xui",read,&v,again,sizeof(again))&&v.reads==reads);assert(!dluma_pause_xui_prepare("OtherMenuInGame.xui",read,&v,again,sizeof(again))&&v.reads==reads);
 v.missing=true;assert(!dluma_pause_xui_prepare("MenuInGame.xui",read,&v,again,sizeof(again))&&!again[0]);v.missing=false;
 // A compiled-only source or malformed XML cannot be converted by XmlLite.
 // Preserve the native path rather than substituting a stock pause screen.
 auto original=v.stock;v.stock=std::string("\0XUIBINARY\xff",11);
 assert(!dluma_pause_xui_prepare("MenuInGame.xui",read,&v,again,sizeof(again))&&!again[0]);
 v.stock="<XUI><broken>";assert(!dluma_pause_xui_prepare("MenuInGame.xui",read,&v,again,sizeof(again))&&!again[0]);
 v.stock="<XUI><UIStackPanel><Id>custom</Id></UIStackPanel></XUI>";
 assert(!dluma_pause_xui_prepare("MenuInGame.xui",read,&v,again,sizeof(again))&&!again[0]);
 v.stock=original;
 v.stock=stock_xml;assert(!dluma_pause_xui_prepare("MenuInGame.xui",read,&v,again,sizeof(again))&&!again[0]);
 HANDLE mutation=CreateFileA(stock,GENERIC_WRITE,FILE_SHARE_READ|FILE_SHARE_WRITE,nullptr,OPEN_EXISTING,0,nullptr);assert(mutation==INVALID_HANDLE_VALUE);
 assert(contents(stock)==stock_xml);puts("pause preload: stock/custom selection,cache reuse,restore,unrelated paths,missing/already-augmented fallback,compiled/malformed/unsupported source fallback,derivation receipt/reset,and immutable pin passed");
}
