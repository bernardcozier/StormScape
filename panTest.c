#include <stdlib.h>
#include <stdio.h>
#include <assert.h>
#include "mix.h"
int main(void){
 initMix();channels=2;prepareStereo(stereo_bank);
 source=(Point3){-1,1,.777f};
 for(int d=-1;d<=1;d+=2){
  source.x=d;updateThunder(1,1);
  float previous=d;
  float out[320],peak[8]={0};
  while(mode){
   unsigned n=HIT-playhead;if(n>160)n=160;
   unsigned start=playhead;
   renderRain(out,n,1,peak,1027);
   assert(last.x==panPosition(start,HIT) && d*(last.x-previous)<=0);previous=last.x;
   for(unsigned i=0;i<n;i++){
    assert(isfinite(out[i*2])&&isfinite(out[i*2+1]));
   }
  }
  assert(previous*d<-.999f&&peak[0]>0&&peak[1]>0);
 }
 puts("PASS");
}
