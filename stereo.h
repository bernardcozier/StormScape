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
static void kernel(int c,float x,float z,float height){
 const float *ir=bank;
 const int ring[3][8]={{0,3,7,11,14,10,6,2},{1,5,9,13,15,12,8,4},{16,18,20,22,23,21,19,17}};
 memset(kernels[c],0,sizeof kernels[c]);
 float d=fminf(1,hypotf(x,z));
 float az=atan2f(x,z)*4/3.14159265359f;if(az<0)az+=8;
 int a=(int)az;float t=az-a,w[24]={0},h=fabsf(height);
 for(int j=0;j<8;j++){
  float v=(1-d)/8+d*(j==a%8?1-t:j==(a+1)%8?t:0);
  w[ring[0][j]]=sqrtf(v*(1-h));
  w[ring[height<0?2:1][j]]=sqrtf(v*h);
 }
  for(int e=0;e<2;e++){
   int peak[24]={0};float mean=0,sum=0;
   for(int j=0;j<24;j++)if(w[j]){
    const float*h=ir+(2*j+e)*NT;
    for(int k=1;k<NT;k++)if(fabsf(h[k])>fabsf(h[peak[j]]))peak[j]=k;
    mean+=w[j]*peak[j];sum+=w[j];
   }
   mean/=sum;
   for(int j=0;j<24;j++)if(w[j]){
    int off=(int)fminf(320,fmaxf(0,PAD+roundf(d*(mean-peak[j]))));
    accumulate(kernels[c][e]+off,ir+(2*j+e)*NT,NT,w[j]);
   }
  }
}
static Point3 last;
static void prepareStereo(const float *ir){
 bank=ir;last.x=2;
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
// Binaural only. Ramp the signed LFE multiplier over 10 ms.
static float lfeSign=1.f,signTarget=1.f;
static int signSteps;
static void setPolarity(int inverted,int idle){
 float goal=inverted?-1.f:1.f;
 if(goal!=signTarget){signTarget=goal;signSteps=480;}
 if(idle){lfeSign=goal;signSteps=0;}
}
static void stereoFrame(const Frame*f,float out[][16]){
 if(moving.x!=last.x||moving.y!=last.y||moving.z!=last.z){
  kernel(8,moving.x,moving.z,moving.y);last=moving;
 }
 for(int c=0;c<12;c++)if(c!=9)for(unsigned i=0;i<f->n;i++){
  float s=f->pcm[i][c];
  if(s)for(int e=0;e<2;e++)accumulate(tails[e]+i,kernels[c][e],LEN,s);
 }
 if(f->ch==12)for(unsigned i=0;i<f->n;i++){
  if(signSteps){
   lfeSign+=(signTarget-lfeSign)/signSteps;
   if(!--signSteps)lfeSign=signTarget;
  }
  for(int e=0;e<2;e++)tails[e][PAD+i]+=f->pcm[i][9]*lfeSign;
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
