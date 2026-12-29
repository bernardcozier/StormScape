enum { CX=881,MAP_CY=238,RAD=148,HX=1121 };
static int mapDrag;
static float axis(int n){
 if(abs(n)<3)return 0;
 if(abs(n)>=RAD-2)return n<0?-1:1;
 return (float)n/RAD;
}
static void moveMarker(HWND w,int x,int y){
 AcquireSRWLockExclusive(&lock);
 if(mapDrag==1){if(!displayedPanEdge&&!(panEnabled&&request>0)){target.x=axis(x-CX);target.z=axis(MAP_CY-y);}}
 else target.y=fminf(1.f,fmaxf(0.f,(MAP_CY-y)/(float)RAD));
 ReleaseSRWLockExclusive(&lock);
 InvalidateRect(w,NULL,FALSE);
}
static void dot(int x,int y,int r,COLORREF c){
 SetDCBrushColor(dc,c);Ellipse(dc,x-r,y-r,x+r+1,y+r+1);
}
#define AMBIENT_COLOR RGB(255,255,255)
#define OVERHEAD_COLOR RGB(205,165,255)
static void rainDot(int x,int y,int number,COLORREF color){
 dot(x,y,13,BG);dot(x,y,11,color);
 wchar_t digit[2]={(wchar_t)(L'0'+number),0};
 RECT bounds={x-11,y-11,x+12,y+12};
 SetTextColor(dc,BG);
 DrawTextW(dc,digit,1,&bounds,DT_CENTER|DT_VCENTER|DT_SINGLELINE);
}
static void drawMap(void){
 wchar_t s[120];
 AcquireSRWLockShared(&lock);
 unsigned active=playing,n=played,total=playDuration,lights=litHits;Point3 p=target;
 float directionFrom=displayedPanEdge!=0.f?displayedPanEdge:p.x;
 ReleaseSRWLockShared(&lock);
 txt(680,12,220,25,INK,L"Rain & Thunder");
 int enabled=panEnabled;
 box(942,10,238,36,enabled?GOLD:SLATE);
 box(680,60,500,398,PANEL);
 HGDIOBJ pen=SelectObject(dc,GetStockObject(NULL_PEN));
 HGDIOBJ brush=SelectObject(dc,GetStockObject(DC_BRUSH));
 int dir=directionFrom<=0?1:-1;
 static int aw=0,ah=12,labelGapWidth=170;
 if(!aw){
  HFONT font=CreateFontW(-17,0,0,0,400,0,0,0,1,0,0,5,0,L"Segoe UI");
  HGDIOBJ prev=SelectObject(dc,font);
  SIZE size={0};
  SIZE gap={0};
  if(GetTextExtentPoint32W(dc,L"Auto Thunder Move",17,&size) && GetTextExtentPoint32W(dc,L"M",1,&gap))labelGapWidth=size.cx+gap.cx;
  size.cx=0;
  GetTextExtentPoint32W(dc,L"TM",2,&size);
  aw=size.cx>0?size.cx:25;
  MAT2 matrix={{0,1},{0,0},{0,0},{0,1}};
  GLYPHMETRICS t,m;
  if(GetGlyphOutlineW(dc,L'T',GGO_METRICS,&t,0,NULL,&matrix)!=GDI_ERROR &&
     GetGlyphOutlineW(dc,L'M',GGO_METRICS,&m,0,NULL,&matrix)!=GDI_ERROR &&
     t.gmBlackBoxY && m.gmBlackBoxY)
   ah=t.gmBlackBoxY<m.gmBlackBoxY?t.gmBlackBoxY:m.gmBlackBoxY;
  SelectObject(dc,prev);DeleteObject(font);
 }
 int labelX=942+(238-labelGapWidth-aw)/2;
 txt(labelX,15,labelGapWidth,17,enabled?BG:INK,L"Auto Thunder Move");
 int left=labelX+labelGapWidth,tail=dir>0?left:left+aw,tip=tail+dir*aw;
 int base=tip-dir*(ah*2/3),top=28-ah/2,shaft=ah/6;
 POINT arrow[]={{tail,28-shaft},{base,28-shaft},{base,top},{tip,28},
                {base,top+ah},{base,28+shaft},{tail,28+shaft}};
 SetDCBrushColor(dc,enabled?BG:INK);Polygon(dc,arrow,7);
 for(int i=-2;i<=2;i++){
  box(CX+i*74,MAP_CY-RAD,1,297,SLATE);
  box(CX-RAD,MAP_CY+i*74,297,1,SLATE);
 }
 const int sx[]={-1,0,1,-1,1,-1,1},sz[]={1,1,1,0,0,-1,-1};
 static const wchar_t *names[]={L"Front Left",L"Center",L"Front Right",L"Side Left",L"Side Right",L"Rear Left",L"Rear Right"};
 for(int j=0;j<7;j++){
  int x=CX+RAD*sx[j],y=MAP_CY-RAD*sz[j];
  if(j==1)dot(x,y,6,DIM);
  txt(x-29,y+(sz[j]<0?12:-33),90,14,DIM,names[j]);
 }
 dot(CX-33,MAP_CY,10,DIM);dot(CX+33,MAP_CY,10,DIM);
 POINT nose[]={{CX-10,MAP_CY-28},{CX,MAP_CY-49},{CX+10,MAP_CY-28}};
 SetDCBrushColor(dc,DIM);Polygon(dc,nose,3);
 dot(CX,MAP_CY,34,DIM);dot(CX,MAP_CY,31,SLATE);
 int x=CX+lroundf(p.x*RAD),y=MAP_CY-lroundf(p.z*RAD);
 HPEN ring=CreatePen(PS_SOLID,active?4:3,GOLD);
 SelectObject(dc,ring);SelectObject(dc,GetStockObject(HOLLOW_BRUSH));
 Ellipse(dc,x-17,y-17,x+18,y+18);
 SelectObject(dc,GetStockObject(NULL_PEN));DeleteObject(ring);
 SelectObject(dc,GetStockObject(DC_BRUSH));
 HFONT digits=CreateFontW(-16,0,0,0,FW_BOLD,0,0,0,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,L"Segoe UI");
 HGDIOBJ oldFont=SelectObject(dc,digits);
 for(int j=0;j<4;j++){
  int k=4+overheadOrder[j];
  rainDot(CX+lroundf(RAD*xy[j][0]),MAP_CY-lroundf(RAD*xy[j][1]),j+1,SEA);
  rainDot(CX+lroundf(RAD*xy[k][0]),MAP_CY-lroundf(RAD*xy[k][1]),j+1,OVERHEAD_COLOR);
 }
 rainDot(CX-RAD,MAP_CY+RAD,1,AMBIENT_COLOR);
 rainDot(CX+RAD,MAP_CY+RAD,2,AMBIENT_COLOR);
 if(active)dot(x,y,17,GOLD);else dot(x,y,10,BG); RECT tb={x-10,y-10,x+11,y+11}; SetTextColor(dc,active?RGB(0,0,0):GOLD); DrawTextW(dc,L"T",1,&tb,DT_CENTER|DT_VCENTER|DT_SINGLELINE);
 SelectObject(dc,oldFont);DeleteObject(digits);
 box(1082,74,1,333,SLATE);
 txt(1099,61,75,15,INK,L"Height");
 box(HX-2,90,4,297,SLATE);
 for(int i=-2;i<=2;i++){int width=i==0?28:14;box(HX-width/2,MAP_CY+i*74,width,1,i==0?GOLD:DIM);}
 txt(HX+15,79,40,14,DIM,L"+1");txt(HX+26,227,28,14,DIM,L"0");txt(HX+15,375,40,14,DIM,L"-1");
 dot(HX,MAP_CY-lroundf(p.y*RAD),9,GOLD);
 SelectObject(dc,brush);SelectObject(dc,pen);
 swprintf(s,120,L"X  %+.3f          Y  %+.3f          Z  %+.3f",p.x,p.y,p.z);
 alignedText(795,402,192,14,GOLD,L"Use mouse to move Thunder",DT_CENTER);
 alignedText(696,427,390,19,GOLD,s,DT_CENTER);
 static const wchar_t *modes[]={L"Thunder 1",L"Thunder 2",L"Thunder 1+2",L"Thunder 3",L"Thunder 4",L"Overlap Thunders"};
 for(int j=0;j<6;j++){
  int bx=680+170*(j%3),by=470+44*(j/3),selected=active==j+1 || (lights&(1u<<j));
  box(bx,by,160,36,selected?GOLD:SLATE);
  if(j==5)alignedText(bx+2,by+5,156,17,selected?BG:GOLD,modes[j],DT_CENTER);
  else txt(bx+14,by+5,145,17,selected?BG:GOLD,modes[j]);
 }
 if(active)swprintf(s,120,L"%ls     /     %ls     %.3f s  /  %.3f s",modes[active-1],paused?L"Paused":L"Playing",n/48000.,total/48000.);
 else wcscpy(s,L"Ready    /    Select a thunder sound to play once");
 txt(680,559,500,16,active?GOLD:DIM,s);
}
