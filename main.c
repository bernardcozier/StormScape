#define COBJMACROS
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <initguid.h>
#include <mmdeviceapi.h>
#include <audioclient.h>
#include <windowsx.h>
#include <spatialaudioclient.h>
#include <mmsystem.h>
#include <stdio.h>
#include "mix.h"
static Point3 target={.x=-1.0f,.y=1.0f,.z=0.777f};
static unsigned playing,played,playDuration,litHits;
static float displayedPanEdge;
static volatile LONG request,panEnabled=1;
static int dragLfe;
static volatile LONG invertLfe;
static int sliderValue(int x,int lfe){
 int width=lfe?200:320;
 return x<=326?0:x>=326+width?100:((x-326)*100+width/2)/width;
}
static const int overheadOrder[4]={2,3,0,1};
static int buttonBit(int row,int col){
 return row?(4<<overheadOrder[col]):(64<<col);
}
static volatile LONG wantW,activeW,availableW,failedW,restartRequested,muteMask;
static int clearMeter;
static volatile LONG lfeBoost=0,volume=100,paused=0,online;
static HANDLE quit;
static SRWLOCK lock=SRWLOCK_INIT;
static wchar_t device[256]=L"Checking Windows default output...";
static unsigned progress;
static int overheadReady;

static float peaks[8];
static const wchar_t deviceError[]=L"Configure Windows Primary Stereo Audio Device and restart StormScape";
static void report(const wchar_t *s){
 AcquireSRWLockExclusive(&lock);lstrcpynW(device,s,256);ReleaseSRWLockExclusive(&lock);
}
static void cleanDeviceName(wchar_t *name){
 wchar_t *out=name;
 for(const wchar_t *p=name;*p;p++){
  if(*p==L')')while(out>name && out[-1]==L' ')--out;
  *out++=*p;
 }
 *out=0;
}
static void identify(IMMDevice*d){
 static const PROPERTYKEY friendly={{0xa45c254e,0xdf1c,0x4efd,{0x80,0x20,0x67,0xd1,0x46,0xa8,0x50,0xe0}},14};
 IPropertyStore *store=NULL;PROPVARIANT v={0};
 if(FAILED(IMMDevice_OpenPropertyStore(d,STGM_READ,&store)))return;
 if(SUCCEEDED(IPropertyStore_GetValue(store,&friendly,&v))&&v.vt==VT_LPWSTR&&v.pwszVal){
 wchar_t label[256];
 lstrcpynW(label,v.pwszVal,256);
 cleanDeviceName(label);
 report(label);
 }
 PropVariantClear(&v);IPropertyStore_Release(store);
}
#define TRY(f) if(FAILED(f))goto done
static int processBlock(BYTE *b,float **objects,int n){
  int restarting=InterlockedExchange(&restartRequested,0);
  if(restarting){restartMix(DEFAULT_TRIM);InterlockedExchange(&paused,0);}
  AcquireSRWLockShared(&lock);source=target;ReleaseSRWLockShared(&lock);
  LONG which=InterlockedExchange(&request,0);
  updateThunder(which,panEnabled);
  if(which>0)InterlockedExchange(&paused,0);
  float pk[8]={0};int idle=paused;
  if(!objects)setPolarity(invertLfe,idle || !mode || !playhead);
  setLfeBoost(lfeBoost,idle || !mode);
  if(!idle){
   if(objects)renderObjects(objects,n,volume*.01f,pk,muteMask);
   else renderRain((float*)b,n,volume*.01f,pk,muteMask);
  }
  AcquireSRWLockExclusive(&lock);
  if(restarting){memset(peaks,0,sizeof peaks);clearMeter=1;}
  if(panRunning){
   target.x=mode?panPosition(playhead,durations[mode]):-panEdge;
   if(!mode)panRunning=0;
  }
  displayedPanEdge=panRunning?panEdge:0.f;
  overheadReady=1;
  for(int i=4;i<8;i++)if(groupLevel[i]<RAMP)overheadReady=0;
  progress=elapsed;playing=mode;played=playhead;playDuration=durations[mode];litHits=overlapLights();
  for(int i=0;i<8;i++)peaks[i]=fmaxf(pk[i],peaks[i]);
  ReleaseSRWLockExclusive(&lock);
 return idle;
}
static int stream(IMMDevice*d){
 IAudioClient*a=NULL;IAudioRenderClient*r=NULL;WAVEFORMATEX*m=NULL;UINT32 size;int started=0;
 TRY(IMMDevice_Activate(d,&IID_IAudioClient,CLSCTX_ALL,NULL,(void**)&a));
 TRY(IAudioClient_GetMixFormat(a,&m));
 unsigned mask=m->wFormatTag==0xfffe&&m->cbSize>=22?((WAVEFORMATEXTENSIBLE*)m)->dwChannelMask:0;
 channels=outputLayout(m->nChannels,mask);
 if(channels!=2){report(deviceError);goto done;}
 if(channels==2){extern const float stereo_bank[];prepareStereo(stereo_bank);}

 WAVEFORMATEXTENSIBLE f={{0xfffe,8,48000,1536000,32,32,22},{32},0x63f,{3,0,16,{128,0,0,170,0,56,155,113}}};
 if(channels==2){f.Format.nChannels=2;f.Format.nBlockAlign=8;f.Format.nAvgBytesPerSec=384000;f.dwChannelMask=3;}
 TRY(IAudioClient_Initialize(a,AUDCLNT_SHAREMODE_SHARED,0x88000000,600000,0,&f.Format,NULL));
 TRY(IAudioClient_GetBufferSize(a,&size));
 TRY(IAudioClient_GetService(a,&IID_IAudioRenderClient,(void**)&r));
 TRY(IAudioClient_Start(a));started=1;
 report(L"Windows default endpoint");identify(d);InterlockedExchange(&online,1);
 while(!wantW && WaitForSingleObject(quit,4)==WAIT_TIMEOUT){
  UINT32 pad;BYTE*b;TRY(IAudioClient_GetCurrentPadding(a,&pad));
  if(pad>=size)continue;
  int n=size-pad;TRY(IAudioRenderClient_GetBuffer(r,n,&b));
  int idle=processBlock(b,NULL,n);
  TRY(IAudioRenderClient_ReleaseBuffer(r,n,idle?AUDCLNT_BUFFERFLAGS_SILENT:0));

 }
done:
 if(started){IAudioClient_Stop(a);InterlockedExchange(&online,0);}
 CoTaskMemFree(m);if(r)IAudioRenderClient_Release(r);if(a)IAudioClient_Release(a);return started;
}
#undef TRY
#define TRY(call) if(FAILED(hr=(call)))goto end
#include "spatial.h"
#include "endpoint.h"
static DWORD WINAPI audio(void*p){
 CoInitializeEx(NULL,COINIT_MULTITHREADED);
 IMMDeviceEnumerator*e=NULL;IMMDevice*d=NULL;
 report(deviceError);
 if(SUCCEEDED(CoCreateInstance(&CLSID_MMDeviceEnumerator,NULL,CLSCTX_ALL,&IID_IMMDeviceEnumerator,(void**)&e))){
  if(SUCCEEDED(IMMDeviceEnumerator_GetDefaultAudioEndpoint(e,eRender,eMultimedia,&d))){
   bindDevice(d);
   while(WaitForSingleObject(quit,0)==WAIT_TIMEOUT){
    if(wantW && availableW){
     HRESULT hr=spatial(d,1);
     if(InterlockedExchange(&activeW,0))returnFrame=0;
     InterlockedExchange(&online,0);
     if(FAILED(hr))InterlockedExchange(&failedW,1);
     InterlockedExchange(&wantW,0);
    }else{
     InterlockedExchange(&wantW,0);
     int opened=stream(d);
     if(!wantW && WaitForSingleObject(quit,0)==WAIT_TIMEOUT){
      if(opened)report(L"Reconnecting headphones...");
      WaitForSingleObject(quit,700);
     }
    }
   }
   IMMDevice_Release(d);
  }
  IMMDeviceEnumerator_Release(e);
 }
 CoUninitialize();return 0;
}
#define BG RGB(10,19,30)
#define PANEL RGB(20,35,50)
#define INK RGB(235,244,255)
#define DIM RGB(160,183,206)
#define SEA RGB(77,231,196)
#define GOLD RGB(255,191,108)
#define SLATE RGB(46,67,87)
static HDC dc;
static void box(int x,int y,int w,int h,COLORREF c){
 RECT rc={x,y,x+w,y+h};SetDCBrushColor(dc,c);FillRect(dc,&rc,GetStockObject(DC_BRUSH));
}
static void alignedText(int x,int y,int w,int sz,COLORREF c,const wchar_t*s,UINT align){
 HFONT font=CreateFontW(-sz,0,0,0,sz>=20?600:400,0,0,0,1,0,0,5,0,L"Segoe UI");
 HGDIOBJ prev=SelectObject(dc,font);SetTextColor(dc,c);
 RECT rc={x,y,x+w,y+sz+9};DrawTextW(dc,s,-1,&rc,align|DT_SINGLELINE|DT_VCENTER|DT_END_ELLIPSIS|DT_NOPREFIX);
 SelectObject(dc,prev);DeleteObject(font);
}
static void txt(int x,int y,int w,int sz,COLORREF c,const wchar_t*s){
 alignedText(x,y,w,sz,c,s,DT_LEFT);
}
static void muteButton(int x,int y,int w,LPCWSTR label,int muted,COLORREF color){
 box(x,y,w,36,muted?color:SLATE);
 txt(x+14,y+5,w-15,w==150?14:w==204?16:17,muted?BG:color,label);
}
static void btn(int x,int y,int w,LPCWSTR s,int on,COLORREF col){
 box(x,y,w,36,on?col:SLATE);txt(x+14,y+5,w-15,w==150?14:w==204?16:17,on?BG:INK,s);
}
#include "map.h"
static const wchar_t *rainMuteStatus(unsigned mask){
 static const wchar_t *const messages[]={
  NULL,L"Side Rain muted",L"Overhead Rain muted",L"Side & Overhead Rain muted",
  L"Ambient Rain muted",L"Side & Ambient Rain muted",L"Overhead & Ambient Rain muted",
  L"Side & Overhead & Ambient Rain muted"
 };
 unsigned groups=mask&3u;
 if((mask&960u)==960u)groups|=1u;
 if((mask&60u)==60u)groups|=2u;
 if((mask&1024u)||(mask&6144u)==6144u)groups|=4u;
 return messages[groups];
}
static int overheadCount(unsigned mask){
 if(mask&2u)return 0;
 int count=0;
 for(int i=0;i<4;i++)if(!(mask&(4u<<i)))count++;
 return count;
}
static const wchar_t *overheadState(int count,int startup,int ready){
 if(startup)return L"Fade-in";
 if(count==0)return L"Silent";
 if(count<4)return L"Partial";
 return ready?L"Full":L"Fade-in";
}
static void draw(){
 wchar_t name[256],str[100];static float bars[8];
 AcquireSRWLockExclusive(&lock);wcscpy(name,device);unsigned t=progress;int ready=overheadReady;
 if(clearMeter){memset(bars,0,sizeof bars);clearMeter=0;}
 for(int i=0;i<8;i++){bars[i]=fmaxf(peaks[i],bars[i]*.82f);peaks[i]=0;}
 ReleaseSRWLockExclusive(&lock);
 SetBkMode(dc,TRANSPARENT);box(0,0,1202,690,BG);
 txt(22,10,435,28,INK,L"StormScape   /   10 Layers Rain");
 txt(468,17,200,16,SEA,L"Stereo Headphones");
 box(22,60,636,113,PANEL);
 txt(38,70,196,18,AMBIENT_COLOR,L"Ambient Rain (2)");
 txt(245,70,180,18,SEA,L"Side Rain (4)");
 LONG mask=muteMask;
 int count=overheadCount(mask);
 swprintf(str,100,L"Overhead Rain (%d)",count);
 txt(436,70,210,18,OVERHEAD_COLOR,str);
 swprintf(str,100,L"%ls     %.4f s   /   %.4f s",!online?L"Waiting":paused?L"Paused":t<AMB_FADE?L"Ambient Rain fade":t<SIDE_START?L"Ambient Rain":t<SIDE_START+EAR_FADE?L"Side Rain fade":t<BG_START?L"Ambient + Side Rain":t<BG_FULL?L"Overhead Rain fade":L"All ten looping",t/48000.,BG_FULL/48000.);
 txt(38,104,390,17,SEA,str);
 txt(436,104,100,16,DIM,overheadState(count,t<BG_FULL,ready));
 txt(540,104,102,16,DIM,L"/   48 kHz");
 box(38,144,604,5,SLATE);box(38,144,604*t/BG_FULL,5,SEA);
 btn(22,182,110,paused?L"Resume":L"Pause",online,SEA);
 btn(22,223,110,L"Restart",0,SEA);
 for(int i=0;i<2;i++){
  int y=186+40*i;
  LONG value=i?lfeBoost:volume;
  if(i){
   if(value%10)swprintf(str,100,L"Thunder LFE +%.1f dB",value*.1);
   else swprintf(str,100,L"Thunder LFE +%ld dB",value/10);
   y-=6;
   txt(326,243,80,13,DIM,L"+0 dB");
   alignedText(446,243,80,13,DIM,L"+10 dB",DT_RIGHT);
   int enabled=online&&!activeW&&!wantW,on=enabled&&invertLfe;
   box(540,223,118,36,on?GOLD:enabled?SLATE:PANEL);
   alignedText(540,228,118,16,on?BG:enabled?GOLD:DIM,L"Invert LFE",DT_CENTER);
  }else swprintf(str,100,L"Volume   %ld%%",value);
  int width=i?200:320;
  txt(153,y,169,i?16:17,i?GOLD:INK,str);box(326,y+10,width,6,SLATE);
  box(326,y+10,value*width/100,6,i?GOLD:SEA);
  box(322+value*width/100,y+4,8,18,INK);
 }
 float pk=0;for(int j=0;j<8;j++)pk=fmaxf(pk,bars[j]);
 txt(22,262,145,16,DIM,activeW?L"Object peak":L"Output peak");
 box(162,272,484,5,SLATE);box(162,272,484*fminf(1,fmaxf(0,1+log10f(pk+1e-9f)/3)),5,SEA);
 static const wchar_t *labels[]={L"Side Rain",L"Overhead Rain",L"Ambient Rain"};

 for(int j=0;j<3;j++){
  int muted=mask&(j==2?1024:1<<j);
  swprintf(str,100,L"%ls %ls",muted?L"Unmute":L"Mute",labels[j]);
  muteButton(22+216*j,303,204,str,muted,j==0?SEA:j==1?OVERHEAD_COLOR:AMBIENT_COLOR);
 }
 static const wchar_t *places[2][4]={{L"Front Left",L"Front Right",L"Side Left",L"Side Right"},{L"Front Left",L"Front Right",L"Rear Left",L"Rear Right"}};
 for(int row=0;row<2;row++)for(int j=0;j<4;j++){
  int muted=mask&buttonBit(row,j);
  swprintf(str,100,L"%ls %d",labels[row],j+1);
  txt(22+162*j,348+76*row,154,14,row?OVERHEAD_COLOR:SEA,str);
  swprintf(str,100,L"%ls %ls",muted?L"Unmute":L"Mute",places[row][j]);
  muteButton(22+162*j,378+76*row,150,str,muted,row?OVERHEAD_COLOR:SEA);
 }
 const wchar_t *status=rainMuteStatus(mask);
 if(status)txt(22,493,636,15,GOLD,status);
 for(int j=0;j<2;j++){
  int x=22+324*j, muted=mask&(2048<<j);
  txt(x,515,312,15,AMBIENT_COLOR,j?L"Ambient Rain 2":L"Ambient Rain 1");
  swprintf(str,100,L"%ls Rear %ls",muted?L"Unmute":L"Mute",j?L"Right":L"Left");
  muteButton(x,540,312,str,muted,AMBIENT_COLOR);
 }
 static DWORD blinkStart;
 static int wasError;
 int isError=wcscmp(name,deviceError)==0;
 DWORD now=GetTickCount();
 if(isError&&!wasError)blinkStart=now;
 wasError=isError;
 if(!isError||(now-blinkStart)%1000<500)
  txt(22,578,636,16,isError?RGB(255,75,75):online?DIM:GOLD,name);
 drawMap();
 AcquireSRWLockShared(&infoLock);Info v=displayInfo;ReleaseSRWLockShared(&infoLock);
 int w=activeW,ok=availableW && (online || wantW) && !failedW;
 box(22,611,1158,66,PANEL);
 btn(32,626,172,L"B   Binaural 3D",online&&!w,SEA);
 if(ok||w)btn(214,626,198,L"W   Windows Spatial",w,SEA);
 else {box(214,626,198,36,BG);txt(228,631,182,17,DIM,L"W   Windows Spatial");}
 txt(430,614,258,14,DIM,L"WINDOWS DEVICE FORMAT");
 txt(430,637,258,16,INK,v.format);
 txt(700,614,300,14,DIM,L"WINDOWS SPATIAL PROVIDER");
 txt(700,637,300,16,INK,v.provider);
 txt(1008,614,168,16,w?SEA:ok?GOLD:DIM,w?L"ACTIVE":ok?L"NOT ACTIVE":L"NOT AVAILABLE");
 txt(1008,639,168,14,DIM,w?L"Press B":failedW?L"Retry via B":ok?L"Press W":L"W disabled");
}
static void selectRenderer(int windows){
 if(windows && (!availableW || !online || failedW))return;
 InterlockedExchange(&failedW,0);
 InterlockedExchange(&wantW,windows);
}
static LRESULT CALLBACK proc(HWND w,UINT msg,WPARAM k,LPARAM l){
 int x=GET_X_LPARAM(l),y=GET_Y_LPARAM(l);
 switch(msg){
 case WM_ERASEBKGND:return 1;
 case WM_TIMER:InvalidateRect(w,NULL,FALSE);return 0;
 case WM_PAINT:{
  PAINTSTRUCT ps;HDC h=BeginPaint(w,&ps);dc=CreateCompatibleDC(h);
  HBITMAP bm=CreateCompatibleBitmap(h,1202,690);HGDIOBJ old=SelectObject(dc,bm);
  draw();BitBlt(h,0,0,1202,690,dc,0,0,SRCCOPY);SelectObject(dc,old);DeleteObject(bm);DeleteDC(dc);EndPaint(w,&ps);return 0;}
 case WM_KEYDOWN:
  if(k=='B'||k=='W'){selectRenderer(k=='W');return 0;}
  if(k==VK_SPACE&&online&&!(l&(1<<30)))InterlockedXor(&paused,1);return 0;
 case WM_LBUTTONDOWN:
  if(y>=626&&y<662){
   if(x>=32&&x<204)selectRenderer(0);
   if(x>=214&&x<412)selectRenderer(1);
   return 0;
  }
  if(x>=680){
   if(x>=942 && x<1180 && y>=10 && y<46){
    if(InterlockedXor(&panEnabled,1))InterlockedExchange(&request,-1);
    InvalidateRect(w,NULL,FALSE);return 0;
   }
   if(y>=470&&y<550&&(y-470)%44<36&&x<1180&&(x-680)%170<160&&online)
    InterlockedExchange(&request,1+(x-680)/170+3*((y-470)/44));
   else if(abs(y-MAP_CY)<=RAD+14){
    mapDrag=abs(x-CX)<=RAD+14?1:abs(x-HX)<=31?2:0;
    if(mapDrag){SetCapture(w);moveMarker(w,x,y);}
   }
   return 0;
  }
  if(y>=540&&y<576&&x>=22&&x<658&&(x-22)%324<312){
   InterlockedXor(&muteMask,2048<<((x-22)/324));
   InvalidateRect(w,NULL,FALSE);return 0;
  }
  if(x>=22&&x<658&&((y>=378&&y<414)||(y>=454&&y<490))){
   if((x-22)%162<150){
    InterlockedXor(&muteMask,buttonBit(y>=454,(x-22)/162));
    InvalidateRect(w,NULL,FALSE);
   }
   return 0;
  }
  if(x>=22&&x<658&&y>=303&&y<339){
   if((x-22)%216<204){
    int group=(x-22)/216;InterlockedXor(&muteMask,group==2?1024:1<<group);
    InvalidateRect(w,NULL,FALSE);
   }
   return 0;
  }
  if(online&&x>=22&&x<132&&y>=182&&y<218)InterlockedXor(&paused,1);
  if(online&&x>=22&&x<132&&y>=223&&y<259){InterlockedExchange(&request,0);InterlockedExchange(&restartRequested,1);}
  if(y>=223&&y<259&&x>=540&&x<658){
   if(online&&!activeW&&!wantW)InterlockedXor(&invertLfe,1);
   InvalidateRect(w,NULL,FALSE);return 0;
  }
  if(y>=219&&x>534)return 0;
  if(x<318||x>654||y<182||y>257)return 0;
  dragLfe=y>=219;SetCapture(w);
  if(dragLfe)InterlockedExchange(&lfeBoost,sliderValue(x,1));
 case WM_CAPTURECHANGED:mapDrag=0;return 0;
 case WM_MOUSEMOVE:
  if(mapDrag&&GetCapture()==w){moveMarker(w,x,y);return 0;}
  if(GetCapture()==w){int v=sliderValue(x,dragLfe);InterlockedExchange(dragLfe?&lfeBoost:&volume,v<0?0:v>100?100:v);}return 0;
 case WM_LBUTTONUP:ReleaseCapture();return 0;
 case WM_DESTROY:PostQuitMessage(0);return 0;
 }
 return DefWindowProcW(w,msg,k,l);
}
int WINAPI wWinMain(HINSTANCE h,HINSTANCE p,LPWSTR args,int show){
 LARGE_INTEGER stamp={0};QueryPerformanceCounter(&stamp);seed=(stamp.LowPart^GetCurrentProcessId()^GetTickCount())|1u;
 initMix();WNDCLASSW c={0};c.hInstance=h;c.lpfnWndProc=proc;c.hCursor=LoadCursor(NULL,IDC_ARROW);c.lpszClassName=L"StormScape";RegisterClassW(&c);
 DWORD style=WS_CAPTION|WS_MINIMIZEBOX|WS_SYSMENU;RECT r={0,0,1202,690};AdjustWindowRect(&r,style,0);
 HWND w=CreateWindowW(c.lpszClassName,L"StormScape Stereo  /  10 Layers Rain",style,CW_USEDEFAULT,CW_USEDEFAULT,r.right-r.left,r.bottom-r.top,NULL,NULL,h,NULL);
 if(!w)return 2;
 quit=CreateEvent(NULL,TRUE,FALSE,NULL);finishInfo=quit;refreshInfo=CreateEvent(NULL,FALSE,FALSE,NULL);
 HANDLE monitor=CreateThread(NULL,0,monitorDevice,NULL,0,NULL);
 HANDLE th=CreateThread(NULL,0,audio,NULL,0,NULL);
 if(!th)report(L"Audio thread unavailable");
 ShowWindow(w,show);SetTimer(w,1,40,NULL);MSG msg;
 while(GetMessage(&msg,NULL,0,0)>0){TranslateMessage(&msg);DispatchMessage(&msg);}
 SetEvent(quit);WaitForSingleObject(th,INFINITE);CloseHandle(th);if(monitor){WaitForSingleObject(monitor,INFINITE);CloseHandle(monitor);}CloseHandle(refreshInfo);CloseHandle(quit);return 0;
}
