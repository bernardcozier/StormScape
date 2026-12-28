#pragma once
#include <math.h>
#include <string.h>
#define FIRLEN 2048
#define RING24 (FIRLEN+160)
static float taps[27][FIRLEN];
typedef struct {float ring[8][RING24];unsigned index;float guard[1];} PairEngine;
static PairEngine moviePairs,soloPairs;
static void resetPairs(PairEngine *m){memset(m,0,sizeof *m);m->guard[0]=1;}
static inline void accumulate(float *restrict dst,const float *restrict ir,int n,float a){
 for(int i=0;i<n;i++)dst[i]+=ir[i]*a;
}
static void convolve(PairEngine*m,const float *bus,int n,int output,int filter){
 float *r=m->ring[output];const float *ir=taps[filter];
 for(int k=0;k<n;k++){
  float a=bus[k];if(a==0)continue;
  int p=(m->index+k)%RING24;
  int cut=RING24-p;if(cut>FIRLEN)cut=FIRLEN;
  accumulate(r+p,ir,cut,a);accumulate(r,ir+cut,FIRLEN-cut,a);
 }
}
static float unitPair(float a){return fminf(1,fmaxf(-1,a));}
// MPC-SpatialClock v1.4 AtmosOutput.cpp, Pan71 (GPL-3.0).
static void native26(float x,float y,float z,float *p){
 float a=atan2f(x,z)*180.f/3.14159265358979323846f;
 float level=1-.29f*y;
 if(hypotf(x,z)<.05f){p[0]=p[1]=level*.70711f;return;}
 int ch[]={4,6,0,2,1,7,5,4};
 if(a< -135)a+=360;
 int j=0;while(j<6&&a>=-90+45*j)j++;
 float t=(a+135-45*j)/(j==6?90.f:45.f);
 float angle=fminf(1,fmaxf(0,t))*3.14159265358979323846f*.5f;
 p[ch[j]]=level*cosf(angle);p[ch[j+1]]=level*sinf(angle);
}
static const int src24[]={0,0,1,1,4,4,5,5,6,6,7,7,9,9,10,10,11,11,12,12,13,13,14,14,8,15,15};
static const int dst24[]={0,1,0,1,4,5,4,5,6,7,6,7,0,1,0,1,6,7,6,7,4,5,4,5,2,4,5};
// Audio-thread only. Ramp each change over 20 ms at 48 kHz.
static float trimGain=1, trimTarget=1;
static int trimSteps, trimSetting=100;
static void setTrim(int value,int idle){
 if(value!=trimSetting){
  trimSetting=value;
  trimTarget=powf(10.f,(value-100)/200.f);
  trimSteps=960;
 }
 if(idle){trimGain=trimTarget;trimSteps=0;}
}
static void renderBoth(PairEngine*m,const Frame*f,float out[][16]){
 float bus[16][160]={0};
 memset(out,0,f->n*sizeof(*out));
 for(unsigned c=0;c<f->ch;c++){
  Element e=f->e[c];if(!e.active||!isfinite(e.gain))continue;
  if(e.kind==1){
   for(unsigned i=0;i<f->n;i++)out[i][3]+=e.gain*f->pcm[i][c];
   continue;
  }
  if(!isfinite(e.x)||!isfinite(e.y)||!isfinite(e.z))continue;
  float pan[8]={0},native[8]={0};native26(e.x,0,e.y,pan);
  native26(e.x,fmaxf(0,fminf(1,e.z)),e.y,native);
  for(int j=0;j<8;j++)if(pan[j]>0){
   for(unsigned i=0;i<f->n;i++){
    out[i][8+j]+=native[j]*(e.gain*f->pcm[i][c]);
    if(e.z==0){
     float a=(pan[j]*e.gain)*f->pcm[i][c];
     out[i][j]+=a;
    }
   }
  }
  if(e.z==0)continue;
  float x=unitPair(e.x),y=unitPair(e.y),z=fabsf(unitPair(e.z)),l=(1-x)*.5f,r=1-l;
  float a=fmaxf(-x,0),b=fmaxf(x,0),mid=1-fabsf(x),front=fmaxf(y,0),rear=fmaxf(-y,0),s=1-fabsf(y);
  float p[]={front*a,front*b,front*mid,0,rear*l,rear*r,s*l,s*r,
  front*mid,front*a,front*b,s*l,s*r,rear*a,rear*b,rear*mid};

  float w[16]={0};
  for(int j=0;j<16;j++)if(p[j]>0){
   w[j]=e.gain*sqrtf(p[j]*(j<8?1-z:z));
   for(unsigned i=0;i<f->n;i++)bus[j][i]+=w[j]*f->pcm[i][c];
  }
 }
 for(int k=0;k<27;k++)convolve(m,bus[src24[k]],f->n,dst24[k],k);
 for(unsigned i=0;i<f->n;i++){
  out[i][11]=out[i][3];
  if(trimSteps){trimGain+=(trimTarget-trimGain)/trimSteps;if(!--trimSteps)trimGain=trimTarget;}
  out[i][3]*=trimGain;
  float pk=0;
  for(int j=0;j<8;j++)if(j!=3){
   float a=trimGain*(out[i][j]+m->ring[j][m->index]+(j==2?bus[2][i]:0));
   m->ring[j][m->index]=0;
   out[i][j]=isfinite(a)?a:0;
   pk=fmaxf(pk,fabsf(out[i][j]));
  }
  float g=m->guard[0];
  m->guard[0]=fminf(g+(1-g)*.000139f,.89f/fmaxf(pk,.89f));
  for(int j=0;j<8;j++)if(j!=3)out[i][j]*=m->guard[0];
  m->index=(m->index+1)%RING24;
 }
}
static float weights[2]={1,0};
static int target21=0,left21;
static void resetFade(int t){target21=t;left21=0;for(int k=0;k<2;k++)weights[k]=(k==t);}
static void advanceFade(int t){
 if(target21!=t){target21=t;left21=1440;}
 if(left21){
  for(int k=0;k<2;k++)weights[k]+=((k==t)-weights[k])/left21;
  if(!--left21)resetFade(t);
 }
}
static float sample21(const float*p,int j){
 if(j==3)return p[j];
 return weights[0]*p[j]+weights[1]*p[8+j];
}
