#include <assert.h>
#include <stdio.h>
#include "mix.h"
int main(void){
 initMix(); channels=2;prepareStereo(stereo_bank);
 static float data[12][480],lr[960],peak[8];float *o[12];int seen[12]={0};
 for(int c=0;c<12;c++)o[c]=data[c];
 source=(Point3){-1,1,.378f};
 assert(returnGain()==1.f);returnFrame=0;
 for(int n=0;n<48000;n++)assert(returnGain()==n/47999.f);
 assert(returnGain()==1.f);
 for(int k=0;k<6000;k++){
  if(k==4400)updateThunder(3,1);
  renderObjects(o,480,1,peak,0);
  for(int c=0;c<12;c++)for(int i=0;i<480;i++){
    assert(isfinite(o[c][i])&&fabsf(o[c][i])<=1);
    if(o[c][i])seen[c]=1;
  }
 }
 for(int c=0;c<12;c++)assert(seen[c]);
 updateThunder(4,1);
 renderRain(lr,480,1,peak,0);assert(playhead==480);
 renderObjects(o,480,1,peak,0);assert(playhead==960);
 prepareStereo(stereo_bank);renderRain(lr,480,1,peak,0);assert(playhead==1440);
 for(int j=0;j<960;j++)assert(isfinite(lr[j]));
 assert(peak[1]>0);puts("12 feeds, stereo and timeline passed");
}
