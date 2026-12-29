#include "frame.h"
#include "pairs.h"
static const float xy[13][2]={{-1,1},{1,1},{-1,0},{1,0},{-.52f,-.23f},{.48f,-.19f},{-.53f,.32f},{.47f,.34f}};
#include "thunder.h"
#include "stereo.h"
enum { DEFAULT_TRIM=30, EAR_FADE=20*48000 };
extern const float filters[],stereo_bank[];
extern const float ear_samples[];
static const unsigned lengths[4]={2556*48,2181*48,6767*48,3909*48};
enum { AMB_END=(38943-15036)*48, SIDE_START=AMB_END/2, AMB_FADE=3*48000 };
enum { LEFT_END=AMB_END };
extern const float ambient[AMB_END],leftRain[LEFT_END];
static unsigned rightCursor,leftCursor;
enum { BG_START=SIDE_START+EAR_FADE+7*48000, BG_FADE=5*48000 };
extern const float bg_samples[];
enum { REAR_LEN=7292*48, REAR_DELAY=REAR_LEN/2, BG_FULL=BG_START+REAR_DELAY+BG_FADE };
static const unsigned bgLen[]={REAR_LEN,REAR_LEN,4811*48,4060*48};
static const unsigned bgOffset[]={0,0,REAR_LEN,REAR_LEN+4811*48};
static unsigned elapsed,phase[8];
static float gain;
enum { RAMP=5*48000, MUTE_STEP=RAMP/480 };
static int groupLevel[10];
static void applyMutes(float *pcm,unsigned mask){

 for(int g=0;g<10;g++){
  unsigned bits=g>=8?(1024u|(2048u<<(g-8))):g<4?(1u|(64u<<g)):(2u|(4u<<(g-4)));
  if(mask&bits)groupLevel[g]=groupLevel[g]>MUTE_STEP?groupLevel[g]-MUTE_STEP:0;
  else if(groupLevel[g]<RAMP)groupLevel[g]+=(g>=8?RAMP/48000:1);
  // Ambient 1 is rear left (11), Ambient 2 rear right (10).
  pcm[g>=8?19-g:g]*=(float)groupLevel[g]/RAMP;
 }


}
static void restartMix(int currentTrim){
 for(int g=0;g<10;g++)groupLevel[g]=RAMP;
 trigger(0);
 resetPairs(&moviePairs);setTrim(currentTrim,1);
 memset(tails,0,sizeof tails);stereoGuard=1;
 memset(phase,0,sizeof phase);elapsed=rightCursor=leftCursor=0;gain=0;
}
static void initMix(void){
 memcpy(taps,filters,sizeof taps);restartMix(DEFAULT_TRIM);
}
static void nextFrame(float *pcm,float level){
 float fade=fminf(1,elapsed/(float)AMB_FADE);
 pcm[10]=ambient[rightCursor]*3.f*fade*level;
 pcm[11]=leftRain[leftCursor]*3.f*fade*level;
 if(++rightCursor==AMB_END)rightCursor=AMB_END/2;
 if(++leftCursor==LEFT_END)leftCursor=LEFT_END/2;
 if(elapsed<SIDE_START){
  memset(pcm,0,8*sizeof(float));elapsed++;return;
 }
 unsigned t=elapsed-SIDE_START;
 float ramp=t>=EAR_FADE?1:t<720000?t/1200000.f:.6f+(t-720000)/600000.f;
 unsigned offset=0;
 for(int j=0;j<4;j++){
  pcm[j]=ear_samples[offset+phase[j]]*ramp*1.5f*level;
  if(++phase[j]==lengths[j])phase[j]=0;
  offset+=lengths[j];
 }
 for(int j=0;j<4;j++){
  unsigned start=BG_START+(j==0?REAR_DELAY:0);
  pcm[4+j]=0;
  if(elapsed>=start){
   float bgGain=elapsed>=start+BG_FADE?1:(float)(elapsed-start)/BG_FADE;
   pcm[4+j]=bg_samples[bgOffset[j]+phase[4+j]]*bgGain*2.0f*level;
   if(++phase[4+j]==bgLen[j])phase[4+j]=0;
  }
 }
 if(elapsed<BG_FULL)elapsed++;
}
static void renderRain(float *out,int frames,float level,float *peak,unsigned mask){
 Frame f={0}; float mix[160][16];
 f.ch=12;f.e[11]=(Element){0,1,-1,-1,0,1};f.e[10]=(Element){0,1,1,-1,0,1};for(int j=0;j<8;j++)f.e[j]=(Element){0,1,xy[j][0],xy[j][1],j>=4,1};
 while(frames){
  f.n=frames>160?160:frames;locate(&f);
  for(unsigned i=0;i<f.n;i++){
   gain+=fmaxf(-1.f/960,fminf(1.f/960,level-gain));
   nextFrame(f.pcm[i],gain);applyMutes(f.pcm[i],mask);thunderSample(f.pcm[i],gain);
  }
  if(channels==2)stereoFrame(&f,mix);else renderBoth(&moviePairs,&f,mix);
  for(unsigned i=0;i<f.n;i++)for(int c=0;c<channels;c++){
   *out++=mix[i][c];peak[c]=fmaxf(peak[c],fabsf(mix[i][c]));
  }
  frames-=f.n;
 }
}

static void renderObjects(float **out,int frames,float level,float *peak,unsigned mask){
 Frame f={0}; int offset=0;
 f.ch=12;f.e[11]=(Element){0,1,-1,-1,0,1};f.e[10]=(Element){0,1,1,-1,0,1};for(int j=0;j<8;j++)f.e[j]=(Element){0,1,xy[j][0],xy[j][1],j>=4,1};
 while(frames){
  f.n=frames>160?160:frames;locate(&f);
  for(unsigned i=0;i<f.n;i++){
   gain+=fmaxf(-1.f/960,fminf(1.f/960,level-gain));
   nextFrame(f.pcm[i],gain);applyMutes(f.pcm[i],mask);thunderSample(f.pcm[i],gain);
  }
  for(unsigned i=0;i<f.n;i++){
   if(trimSteps){trimGain+=(trimTarget-trimGain)/trimSteps;if(!--trimSteps)trimGain=trimTarget;}
   for(int c=0;c<12;c++){
    // +5 dB before Windows Spatial on every object, including LFE.
    float value=f.pcm[i][c]*trimGain*1.778279410f;
    out[c][offset+i]=fmaxf(-1.f,fminf(1.f,value));
    peak[0]=fmaxf(peak[0],fabsf(out[c][offset+i]));
   }
  }
  offset+=f.n;frames-=f.n;
 }
}
