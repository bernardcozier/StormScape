#include <assert.h>
#include <stdio.h>
#include "mix.h"
int main(){
 initMix();
 for(int i=0;i<95*48000;i++){
 float a[12];nextFrame(a,1);
 assert(rightCursor==leftCursor);
 int rr=i<1147536?i:573768+i%573768;
 int ll=i<1147536?i:573768+i%573768;
 assert(a[10]==ambient[rr]*3.f*fminf(1,i/144000.f));
 assert(a[11]==leftRain[ll]*3.f*fminf(1,i/144000.f));
 int side=i-573768;
 if(i==573768)assert(phase[0]==1&&phase[1]==1&&phase[2]==1&&phase[3]==1);
 unsigned off=0;
 for(int j=0;j<4;j++){
 float expected=side<0?0:ear_samples[off+side%lengths[j]]*1.5f*(side<720000?side/1200000.f:fminf(1,.6f+(side-720000)/600000.f));
 assert(fabsf(a[j]-expected)<1e-7);
 off+=lengths[j];
 }
 off=0;
 assert(bgLen[0]==350016 && bgLen[1]==350016);
 if(side>=1471008)assert((phase[5]+350016-phase[4])%350016==175008);
 for(int j=0;j<4;j++){
 int t=side-1296000-(j==0?175008:0);
 float expected=t<0?0:bg_samples[off+t%bgLen[j]]*fminf(1,t/240000.f)*2.0f;
 assert(fabsf(a[4+j]-expected)<1e-7);
 if(j)off+=bgLen[j];
 }
 }
 for(unsigned m=0;m<2048;m++){
  float a[12];
  for(int i=0;i<RAMP;i++){
   for(int j=0;j<8;j++)a[j]=1;
   a[10]=a[11]=1;applyMutes(a,m);
  }
  assert(a[10]==!(m&1024)&&a[11]==a[10]);
  for(int j=0;j<8;j++)assert(a[j]==!(m&(j<4?(1|(64<<j)):(2|(4<<(j-4))))));
 }
 for(channels=2;channels<=8;channels+=6){
 initMix();if(channels==2)prepareStereo(stereo_bank);
 float reference[480*8],tmp[8]={0};
 renderRain(reference,480,1.0f,tmp,0);restartMix(DEFAULT_TRIM);
 float peak[8]={0},out[480*8];
 for(int i=0;i<69*48000;i+=480){
 renderRain(out,480,1.0f,peak,0);
 if(channels==8 && i+480<=573768)for(int c=0;c<8;c++)if(c!=5&&c!=4)assert(peak[c]==0);
 if(channels==8 && i==573120)assert(peak[5]>0&&peak[4]>0);

 for(int k=0;k<480*channels;k++)assert(isfinite(out[k])&&fabsf(out[k])<.9);}
 for(int j=0;j<channels;j++){printf("%g ",peak[j]);assert((peak[j]>0)==(j!=3));}
 puts("");
 for(int i=0;i<9;i++)renderRain(out,480,1,tmp,1027);
 for(int k=0;k<480*channels;k++)assert(out[k]==0);
 for(int j=0;j<8;j++)assert(phase[j]==(69*48000+9*480-(j==4?175008:0)-(j<4?SIDE_START:BG_START))%(j<4?lengths[j]:bgLen[j-4]));
 renderRain(out,480,1,tmp,0);
 for(int g=0;g<10;g++)assert(groupLevel[g]==(g>=8?2400:480));
 for(int i=480;i<RAMP;i++){float row[12]={0};applyMutes(row,0);}
 for(int g=0;g<10;g++)assert(groupLevel[g]==RAMP);
 puts("Mute and phase checks passed");
 restartMix(45);assert(trimSetting==45);
 assert(elapsed==0&&gain==0&&leftCursor==0&&rightCursor==0);
 for(int j=0;j<8;j++)assert(phase[j]==0);
 restartMix(DEFAULT_TRIM);
 renderRain(out,480,1.0f,tmp,0);
 assert(!memcmp(reference,out,480*channels*sizeof(float)));
 puts("Restart matches fresh playback");
 for(int m=1;m<=3;m++){
  float row[10];trigger(m);
  for(int i=0;i<HIT;i++){
   thunderSample(row,1);
   if(i>=240&&i<HIT-240){
    assert(row[9]==hitBank[2][i]*3);
    assert(row[8]==(m==3?.5f*(hitBank[0][i]+hitBank[1][i]):hitBank[m-1][i])*4);
   }
  }
  thunderSample(row,1);assert(!mode&&!row[8]&&!row[9]);
 }
 unsigned seen=0,times[4]={0};
 for(int pass=0;pass<200;pass++){
  int m=pass<2?4+pass:6;
  unsigned prev=choice;
  trigger(m);float row[10];
  if(m==6){
   assert(choice!=prev&&choice<6);
   if(seen&(1u<<choice))continue;
   seen|=1u<<choice;
   unsigned t=0,mask=0;
   for(int j=0;j<3;j++){
    unsigned id=orders[choice][j];mask|=1u<<id;
    assert(starts[j]==t);times[id]=t;
    if(j==2)assert(durations[6]==t+lengthsHit[id]);
    t+=lengthsHit[id]/2;
   }
   times[1]=times[0];assert(mask==13);
  }
  for(unsigned i=0;i<durations[m];i++){
   assert(mode==m);thunderSample(row,1);
   float audio=0,sub=0;
   for(int k=0;k<4;k++){
    if(m!=6&&k!=m-2)continue;
    int j=(int)i-(m==6?(int)times[k]:0);
    if(j<0||j>=lengthsHit[k])continue;
    float env=fminf(1,fminf(j,lengthsHit[k]-1-j)/240.f);
    if(k==2)env=fminf(env,(lengthsHit[k]-1-j)/47999.f);
    audio+=strikes[k][j]*(k<2?2:4)*env;
    if(k!=1)sub+=bass[k][j]*3*env;
   }
   assert(fabsf(row[8]-audio)<1e-6&&fabsf(row[9]-sub)<1e-6);
  }
  thunderSample(row,1);assert(!mode&&!row[8]&&!row[9]);
 }
 assert(seen==63);puts("Six orders verified");
 trigger(1);renderRain(out,480,1,tmp,1027);
 assert(playhead==480);trigger(2);assert(!playhead&&mode==2);
 trigger(6);
 float thpk[8]={0};
 for(int i=0;i<2820;i++){
  source=(Point3){sinf(i*.02f),.5f+.5f*cosf(i*.01f),cosf(i*.02f)};
  renderRain(out,480,1,thpk,1027);
  for(int k=0;k<480*channels;k++)assert(isfinite(out[k])&&fabsf(out[k])<.9);
 }
 assert(!mode&&playhead==durations[6]);
 for(int j=0;j<channels;j++)assert(thpk[j]>0);
 for(int k=0;k<480*channels;k++)assert(!out[k]);
 puts("Thunder, movement, LFE and stop passed");}
}
