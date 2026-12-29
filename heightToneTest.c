#include <stdlib.h>
#include <stdio.h>
#include "mix.h"
int main(int argc,char**argv){
 initMix();channels=2;prepareStereo(stereo_bank);source=(Point3){-1,1,.777f};updateThunder(1,1);
 for(int b=0;b<2931;b++){
 if(argc>1 && b%5==0)source.y=argc==3?(float)((b/5)%2):fabsf((b%100)/50.f-1);
 Frame f={0};f.n=160;f.ch=12;locate(&f);float out[160][16];
 for(int i=0;i<160;i++)f.pcm[i][8]=.1f*sinf(2*3.141592653589793*80*(playhead++%600)/48000);
 stereoFrame(&f,out);for(int i=0;i<160;i++)fwrite(out[i],4,2,stdout);
 }}
