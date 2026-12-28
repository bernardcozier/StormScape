enum { HIT=9773*48, THIRD=14359*48, FOURTH=11052*48 };
extern const float hitBank[3][HIT], extraBank[2*(THIRD+FOURTH)];
typedef struct {float x,y,z;} Point3;
static Point3 source={0,1,0},moving;
static unsigned mode,playhead;
static const unsigned lengthsHit[]={HIT,HIT,THIRD,FOURTH};
static unsigned durations[]={0,HIT,HIT,HIT,THIRD,FOURTH,0};
static const unsigned orders[6][3]={{0,2,3},{0,3,2},{2,0,3},{2,3,0},{3,0,2},{3,2,0}};
static unsigned choice=6,seed=1,starts[3];
static void shuffleHits(void){
 unsigned previous=choice;
 do{
  seed^=seed<<13;seed^=seed>>17;seed^=seed<<5;
  choice=seed%6;
 }while(choice==previous);
 unsigned t=0;
 for(int i=0;i<3;i++){
  unsigned len=lengthsHit[orders[choice][i]];
  starts[i]=t;durations[6]=t+len;t+=len/2;
 }
}
static const float *const strikes[]={hitBank[0],hitBank[1],extraBank,extraBank+2*THIRD};
static const float *const bass[]={hitBank[2],hitBank[2],extraBank+THIRD,extraBank+2*THIRD+FOURTH};
static int panRunning;
static float panEdge;
static float panPosition(unsigned n,unsigned length){
 return panEdge*(1.f-2.f*n/length);
}
static void trigger(unsigned which){
 if(which==6)shuffleHits();
 mode=which;playhead=0;moving=source;
}
static void addHit(float *row,unsigned id,unsigned n,float level,int pair){
 unsigned len=lengthsHit[id];
 if(n>=len)return;
 float edge=fminf(1,fminf(n,len-1-n)/240.f);
 if(id==2)edge=fminf(edge,(len-1-n)/47999.f);
 float s=pair?.5f*(hitBank[0][n]+hitBank[1][n]):strikes[id][n];
 row[8]+=s*4*level*edge;
 row[9]+=bass[id][n]*3*level*edge;
}
// Tenths of a decibel. Smooth live changes over 10 ms.
static float bassGain=1.f,bassTarget=1.f;
static int bassSteps,bassSetting;
static void setLfeBoost(int value,int idle){
 if(value!=bassSetting){
  bassSetting=value;
  bassTarget=powf(10.f,value/200.f);
  bassSteps=480;
 }
 if(idle){bassGain=bassTarget;bassSteps=0;}
}
static void thunderSample(float *row,float level){
 row[8]=row[9]=0;
 if(!mode)return;
 unsigned n=playhead++;
 if(mode==6){
  for(int i=0;i<3;i++)if(n>=starts[i]){
   unsigned id=orders[choice][i];
   addHit(row,id,n-starts[i],level,id==0);
  }
 }else addHit(row,mode==3?0:mode<3?mode-1:mode-2,n,level,mode==3);
 if(bassSteps){
  bassGain+=(bassTarget-bassGain)/bassSteps;
  if(!--bassSteps)bassGain=bassTarget;
 }
 row[9]*=bassGain;
 if(playhead==durations[mode])mode=0;
}
static float follow(float a,float b,float step){
 return a+fmaxf(-step,fminf(step,b-a));
}
static void locate(Frame *f){
 float step=f->n/480.f;
 if(panRunning && mode) moving.x=panPosition(playhead,durations[mode]);
 else moving.x=follow(moving.x,source.x,step);
 moving.y=follow(moving.y,source.y,step);
 moving.z=follow(moving.z,source.z,step);
 f->e[8]=(Element){0,1,moving.x,moving.z,moving.y,1};
 f->e[9]=(Element){1,1,0,0,0,1};
}

// Publish individual button highlights from the same schedule as the mixer.
static unsigned overlapLights(void){
 if(mode!=6 || choice>=6)return 0;
 unsigned lights=0;
 for(unsigned i=0;i<3;i++){
  unsigned id=orders[choice][i];
  if(playhead>=starts[i] && playhead-starts[i]<lengthsHit[id])
   lights |= id==0 ? 4u : (1u<<(id+1));
 }
 return lights;
}

// Only a fresh selection shuffles the overlap sequence.
static void updateThunder(int which,int enabled){
 if(which<0){panRunning=0;trigger(0);return;}
 if(which>0)trigger(which);
 if(!mode || !enabled){panRunning=0;return;}
 if(which>0 || !panRunning){
  playhead=0;
  moving=source;
  panEdge=source.x<=0?-1.f:1.f;
  moving.x=panEdge;
  panRunning=1;
 }
}
