// SpatialClock 2.5 decoder/stereo.rs specialized to the fixed rain and thunder positions.
enum { NT=1024, PAD=160, LEN=1344 };
static float kernels[13][2][LEN], tails[2][LEN+160], stereoGuard;
static int channels=8;
static int outputLayout(int count,unsigned mask){
 if(count==2&&(!mask||mask==3))return 2;
 if(count==8&&(!mask||mask==0x63f))return 8;
 return 0;
}
static const float *bank;
static int peakIndex[2][24];
typedef float StereoIR[2][LEN];
static void buildKernel(StereoIR dst,float x,float z,float height,int fractional){
 const float *ir=bank;
 const int ring[3][8]={{0,3,7,11,14,10,6,2},{1,5,9,13,15,12,8,4},{16,18,20,22,23,21,19,17}};
 memset(dst,0,sizeof(StereoIR));
 float d=fminf(1,hypotf(x,z));
 float az=atan2f(x,z)*4/3.14159265359f;if(az<0)az+=8;
 int a=(int)az;float t=az-a,w[24]={0},h=fabsf(height);
 for(int j=0;j<8;j++){
  float v=(1-d)/8+d*(j==a%8?1-t:j==(a+1)%8?t:0);
  w[ring[0][j]]=sqrtf(v*(1-h));
  w[ring[height<0?2:1][j]]=sqrtf(v*h);
 }
  for(int e=0;e<2;e++){
   const int *peak=peakIndex[e];float mean=0,sum=0;
   for(int j=0;j<24;j++)if(w[j]){
    mean+=w[j]*peak[j];sum+=w[j];
   }
   mean/=sum;
   for(int j=0;j<24;j++)if(w[j]){
    float delta=d*(mean-peak[j]);
    if(fractional){
     // Four-point Lagrange delay. Keep every tap inside the padded kernel.
     float delay=fmaxf(0,fminf(LEN-NT,PAD+delta));
     int base=(int)delay;
     const float *src=ir+(2*j+e)*NT;
     if(delay==base){accumulate(dst[e]+base,src,NT,w[j]);continue;}
     int first=base<1?0:base-1;
     if(first>LEN-NT-3)first=LEN-NT-3;
     float u=delay-first;
     for(int k=0;k<4;k++){
      float weight=w[j];
      for(int q=0;q<4;q++)if(q!=k)weight*=(u-q)/(k-q);
      accumulate(dst[e]+first+k,src,NT,weight);
     }
     continue;
    }
    int off=(int)fminf(320,fmaxf(0,PAD+roundf(delta)));
    accumulate(dst[e]+off,ir+(2*j+e)*NT,NT,w[j]);
   }
  }
}
static void kernel(int c,float x,float z,float height){buildKernel(kernels[c],x,z,height,c==8);}
static Point3 last;
static void prepareStereo(const float *ir){
 last.x=2;if(bank!=ir){bank=ir;
 // Each impulse response is fixed for the lifetime of this bank.
 for(int e=0;e<2;e++)for(int j=0;j<24;j++){
  const float *h=ir+(2*j+e)*NT;
  int peak=0;
  for(int k=1;k<NT;k++)if(fabsf(h[k])>fabsf(h[peak]))peak=k;
  peakIndex[e][j]=peak;
 }
 }
 memset(tails,0,sizeof tails);stereoGuard=1;
 kernel(10,1,-1,0);kernel(11,-1,-1,0);
 for(int c=0;c<8;c++)kernel(c,xy[c][0],xy[c][1],c>=4);
}
enum { RETURN_FRAMES=48000 };
static unsigned returnFrame=RETURN_FRAMES;
static float returnGain(void){
 if(returnFrame>=RETURN_FRAMES)return 1.f;
 return (float)returnFrame++/(RETURN_FRAMES-1);
}
static void stereoFrame(const Frame*f,float out[][16]){
 // Interpolate thunder filter coefficients for one input block only on
 // height changes or manual map motion. Leave automatic X alone.
 int manualXZ=!panRunning && (moving.x!=last.x || moving.z!=last.z);
 int rampFilter=last.x!=2 && (moving.y!=last.y || manualXZ);
 if(rampFilter)memcpy(kernels[12],kernels[8],sizeof(StereoIR));
 if(moving.x!=last.x||moving.y!=last.y||moving.z!=last.z){
  kernel(8,moving.x,moving.z,moving.y);last=moving;
 }
 for(int c=0;c<12;c++)if(c!=9)for(unsigned i=0;i<f->n;i++){
  float s=f->pcm[i][c];
  if(!s)continue;
  if(c==8 && rampFilter){
   float t=(i+1.f)/f->n;
   for(int e=0;e<2;e++){
    accumulate(tails[e]+i,kernels[12][e],LEN,s*(1.f-t));
    accumulate(tails[e]+i,kernels[8][e],LEN,s*t);
   }
  }else for(int e=0;e<2;e++)accumulate(tails[e]+i,kernels[c][e],LEN,s);
 }
 if(f->ch==12)for(unsigned i=0;i<f->n;i++){
  // Invert LFE only in the binaural mix. Spatial objects retain source polarity.
  for(int e=0;e<2;e++)tails[e][PAD+i]-=f->pcm[i][9];
 }
 for(unsigned i=0;i<f->n;i++){
  if(trimSteps){trimGain+=(trimTarget-trimGain)/trimSteps;if(!--trimSteps)trimGain=trimTarget;}
  float l=tails[0][i]*trimGain,r=tails[1][i]*trimGain;
  stereoGuard=fminf(stereoGuard+(1-stereoGuard)*.000139f,.89f/fmaxf(.89f,fmaxf(fabsf(l),fabsf(r))));
  float scale=stereoGuard*returnGain();
  out[i][0]=l*scale;out[i][1]=r*scale;
 }
 for(int e=0;e<2;e++){
  memmove(tails[e],tails[e]+f->n,LEN*sizeof(float));
  memset(tails[e]+LEN,0,160*sizeof(float));
 }
}
