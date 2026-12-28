#include <roapi.h>
#include <winstring.h>
#include <wchar.h>
typedef struct { wchar_t name[256],format[96],provider[128]; } Info;
static SRWLOCK infoLock=SRWLOCK_INIT;
static Info displayInfo;
static wchar_t boundId[512];
static HANDLE finishInfo,refreshInfo;
static void bindDevice(IMMDevice *dev){
 LPWSTR id=NULL;
 if(dev)IMMDevice_GetId(dev,&id);
 AcquireSRWLockExclusive(&infoLock);
 lstrcpynW(boundId,id?id:L"",512);
 displayInfo=(Info){L"Checking...",L"Checking...",L"Checking..."};
 ReleaseSRWLockExclusive(&infoLock);
 CoTaskMemFree(id);SetEvent(refreshInfo);
}
static void readDevice(IMMDevice *d,Info *out){
 static const PROPERTYKEY friendly={{0xa45c254e,0xdf1c,0x4efd,{0x80,0x20,0x67,0xd1,0x46,0xa8,0x50,0xe0}},14};
 IPropertyStore *store=NULL;PROPVARIANT v={0};
 if(FAILED(IMMDevice_OpenPropertyStore(d,STGM_READ,&store)))return;
 if(SUCCEEDED(IPropertyStore_GetValue(store,&friendly,&v))&&v.vt==VT_LPWSTR&&v.pwszVal)
  lstrcpynW(out->name,v.pwszVal,256);
 PropVariantClear(&v);
 if(SUCCEEDED(IPropertyStore_GetValue(store,&PKEY_AudioEngine_DeviceFormat,&v))&&v.vt==VT_BLOB&&v.blob.pBlobData&&v.blob.cbSize>=16){
  WAVEFORMATEXTENSIBLE ex={0};memcpy(&ex,v.blob.pBlobData,min(sizeof ex,v.blob.cbSize));
  WAVEFORMATEX f=ex.Format;unsigned bits=f.wBitsPerSample,tag=f.wFormatTag;
  if(tag==0xfffe&&f.cbSize>=22&&v.blob.cbSize>=sizeof ex){
   unsigned valid=ex.Samples.wValidBitsPerSample;
   if(valid&&valid<=bits)bits=valid;
   tag=ex.SubFormat.Data1;
  }
  if(bits&&f.nSamplesPerSec)swprintf(out->format,96,L"%u-bit %ls  /  %lu Hz  /  %u ch",bits,tag==1?L"PCM":tag==3?L"float":L"audio",f.nSamplesPerSec,(unsigned)f.nChannels);
 }
 PropVariantClear(&v);IPropertyStore_Release(store);
}
// Native Windows.Media.Audio WinRT ABI. Slots 0..5 are IInspectable.
#define RT(name) static __typeof__(&name) p##name
RT(RoInitialize);RT(RoUninitialize);RT(RoGetActivationFactory);
RT(WindowsCreateString);RT(WindowsDeleteString);RT(WindowsGetStringRawBuffer);
static int runtime(void){
 HMODULE m=GetModuleHandleW(L"combase.dll");if(!m)return 0;
 #define RESOLVE(f) p##f=(__typeof__(&f))GetProcAddress(m,#f);if(!p##f)return 0
 RESOLVE(RoInitialize);RESOLVE(RoUninitialize);RESOLVE(RoGetActivationFactory);
 RESOLVE(WindowsCreateString);RESOLVE(WindowsDeleteString);RESOLVE(WindowsGetStringRawBuffer);
 return SUCCEEDED(pRoInitialize(RO_INIT_MULTITHREADED));
}
typedef HRESULT (WINAPI *StringGetter)(void*,HSTRING*);
typedef HRESULT (WINAPI *ForDevice)(void*,HSTRING,void**);
static void *factory(const wchar_t *name,const IID *iid){
 HSTRING h=NULL;void *p=NULL;
 if(SUCCEEDED(pWindowsCreateString(name,wcslen(name),&h))){
  pRoGetActivationFactory(h,iid,&p);pWindowsDeleteString(h);
 }
 return p;
}
static int getter(void *o,int slot,wchar_t *s){
 HSTRING h=NULL;
 if(FAILED(((StringGetter)(*(void***)o)[slot])(o,&h)))return 0;
 PCWSTR v=pWindowsGetStringRawBuffer(h,NULL);lstrcpynW(s,v?v:L"",128);
 pWindowsDeleteString(h);return 1;
}
static const IID configId={0x3ec37f7b,0x936d,0x4e04,{0x97,0x28,0x28,0x27,0xd9,0xf7,0x58,0xc4}};
static const IID subtypeIds[]={
 {0xb3de8a47,0x83ee,0x4266,{0xa9,0x45,0xbe,0xdf,0x50,0x7a,0xfe,0xed}},
 {0x4565e6cb,0xd95b,0x5621,{0xb6,0xaf,0x0e,0x88,0x49,0xc5,0x7c,0x80}}};
static void provider(const wchar_t *id,Info *out){
 void *f=factory(L"Windows.Media.Audio.SpatialAudioDeviceConfiguration",&configId);
 if(!f)return;
 wchar_t path[640],active[128]={0};int ok=0;
 swprintf(path,640,L"\\\\?\\SWD#MMDEVAPI#%ls#{e6327cad-dcec-4949-ae8a-991e976a79d2}",id);
 for(int i=0;i<2&&!ok;i++){
  PCWSTR key=i?id:path;HSTRING h=NULL;void *c=NULL;
  if(FAILED(pWindowsCreateString(key,wcslen(key),&h)))continue;
  HRESULT hr=((ForDevice)(*(void***)f)[6])(f,h,&c);
  pWindowsDeleteString(h);
  if(SUCCEEDED(hr)&&c){ok=getter(c,9,active);IUnknown_Release((IUnknown*)c);}
 }
 IUnknown_Release((IUnknown*)f);
 if(!ok)return;
 PCWSTR a=active+(*active==L'{');
 if(!*a||!wcsncmp(a,L"00000000-0000-0000-0000-000000000000",36)){wcscpy(out->provider,L"Off");return;}
 static const wchar_t *labels[]={L"Windows Sonic for Headphones",L"Dolby Atmos for Headphones",L"Dolby Atmos for Home Theater",L"Dolby Atmos for Speakers",L"DTS Headphone:X",L"DTS:X Ultra",L"DTS:X for Home Theater"};
 lstrcpynW(out->provider,active,128);
 for(int k=0;k<2;k++){
  void *t=factory(L"Windows.Media.Audio.SpatialAudioFormatSubtype",&subtypeIds[k]);if(!t)continue;
  int found=0;
  for(int j=0;j<(k?1:6);j++){
   wchar_t v[128];
   if(getter(t,6+j,v)&&*v&&!_wcsnicmp(a,v+(*v==L'{'),36)){
    wcscpy(out->provider,labels[6*k+j]);found=1;break;
   }
  }
  IUnknown_Release((IUnknown*)t);if(found)break;
 }
}
static DWORD WINAPI monitorDevice(void *unused){
 if(FAILED(CoInitializeEx(NULL,COINIT_MULTITHREADED)))return 0;
 int rt=runtime();HANDLE ev[]={finishInfo,refreshInfo};
 IMMDeviceEnumerator *en=NULL;
 CoCreateInstance(&CLSID_MMDeviceEnumerator,NULL,CLSCTX_ALL,&IID_IMMDeviceEnumerator,(void**)&en);
 while(WaitForMultipleObjects(2,ev,FALSE,1000)!=WAIT_OBJECT_0){
  wchar_t id[512];AcquireSRWLockShared(&infoLock);wcscpy(id,boundId);ReleaseSRWLockShared(&infoLock);
  if(!*id)continue;
  Info next={L"Unavailable",L"Unavailable",L"Unavailable"};IMMDevice *d=NULL;
  int capable=0;
  if(en&&SUCCEEDED(IMMDeviceEnumerator_GetDevice(en,id,&d))){
   readDevice(d,&next);capable=SUCCEEDED(spatial(d,0));IMMDevice_Release(d);
   if(rt)provider(id,&next);
  }
  if(!wcscmp(next.provider,L"Off")){capable=0;if(activeW)InterlockedExchange(&wantW,0);}
  if(!capable && !activeW)InterlockedExchange(&failedW,0);
  InterlockedExchange(&availableW,capable);
  AcquireSRWLockExclusive(&infoLock);if(!wcscmp(id,boundId))displayInfo=next;ReleaseSRWLockExclusive(&infoLock);
 }
 if(en)IMMDeviceEnumerator_Release(en);
 if(rt)pRoUninitialize();CoUninitialize();return 0;
}
