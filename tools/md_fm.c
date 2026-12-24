/* Fast version of tools/md_synth.py's YM2612 channel for whole songs (built and called by tools/music_gbc.py).
   stdin (binary, little endian): int32 nframes, nvoices; nvoices * 30 int32 voice params
   (alg, fb, then slots 1..4: mul*2, tl, ar, d1r, d2r, dl, rr, rs less the last slot's order - see music_gbc.py);
   nframes * 5 int32: keyon, keyed, freq word, voice index (-1 none), volume.
   stdout: float32 samples at 53267 Hz (n per frame = the running 887/888 count). */
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <stdint.h>
#define SR (53693175.0/7/144)
static const uint8_t INC[18][8]={{0,1,0,1,0,1,0,1},{0,1,0,1,1,1,0,1},{0,1,1,1,0,1,1,1},{0,1,1,1,1,1,1,1},
{1,1,1,1,1,1,1,1},{1,1,1,2,1,1,1,2},{1,2,1,2,1,2,1,2},{1,2,2,2,1,2,2,2},{2,2,2,2,2,2,2,2},{2,2,2,4,2,2,2,4},
{2,4,2,4,2,4,2,4},{2,4,4,4,2,4,4,4},{4,4,4,4,4,4,4,4},{4,4,4,8,4,4,4,8},{4,8,4,8,4,8,4,8},{4,8,8,8,4,8,8,8},
{8,8,8,8,8,8,8,8},{0}};
enum{OFF,ATT,DEC,SUS,REL};
typedef struct{int alg,fb,mul2[4],tl[4],ar[4],d1r[4],d2r[4],dl[4],rr[4],rs[4];}V;
static const int CAR[8]={8,8,8,8,10,14,14,15};
int main(void){
  int32_t nf,nv;if(fread(&nf,4,1,stdin)!=1||fread(&nv,4,1,stdin)!=1)return 1;
  V*v=malloc(sizeof(V)*(nv+1));if(fread(v,sizeof(V),nv,stdin)!=(size_t)nv)return 1;
  int32_t*F=malloc(20L*nf);if(fread(F,20,nf,stdin)!=(size_t)nf)return 1;
  int att[4]={1023,1023,1023,1023},st[4]={0};double ph[4]={0},h0=0,h1=0,acc=0;unsigned eg=0;int sub=0,prev=0;
  float*buf=malloc(4*1000);double lv[4]={0};double K=8*M_PI;
  for(int f=0;f<nf;f++){int32_t*q=F+f*5;acc+=SR/60;int n=(int)acc;acc-=n;V*p=q[3]>=0?&v[q[3]]:0;
    if(q[0])for(int s=0;s<4;s++){st[s]=ATT;ph[s]=0;}
    else if(prev&&!q[1])for(int s=0;s<4;s++)if(st[s])st[s]=REL;
    prev=q[1];int w=q[2],fn=w&0x7FF,blk=(w>>11)&7,kc=(blk<<2)|(fn>>9);double fr=fn*(double)(1<<blk)*SR/2097152.0;
    for(int i=0;i<n;i++){
      if(!p){buf[i]=0;continue;}
      if(sub==0){eg++;for(int s=0;s<4;s++){if(!st[s])continue;int ks=kc>>(3-p->rs[s]);
        int rate=st[s]==ATT?p->ar[s]*2:st[s]==DEC?p->d1r[s]*2:st[s]==SUS?p->d2r[s]*2:p->rr[s]*4+2;
        int r=rate?rate+ks:0;if(r>63)r=63;
        if(st[s]==ATT&&r>=62){att[s]=0;st[s]=DEC;continue;}
        int sh,row;if(r<=1){sh=0;row=17;}else if(r<48){sh=11-(r>>2);row=r&3;}else if(r<60){sh=0;row=4+r-48;}else{sh=0;row=16;}
        if(eg&((1u<<sh)-1))continue;int inc=INC[row][(eg>>sh)&7];
        if(st[s]==ATT){att[s]+=((~att[s])*inc)>>4;if(att[s]<=0){att[s]=0;st[s]=DEC;}}
        else{att[s]+=inc;if(att[s]>1023)att[s]=1023;int sl=p->dl[s]==15?1023:p->dl[s]<<5;
          if(st[s]==DEC&&att[s]>=sl)st[s]=SUS;if(st[s]==REL&&att[s]>=1023)st[s]=OFF;}}
        for(int s=0;s<4;s++){int a=att[s]+(p->tl[s]<<3);if((CAR[p->alg]>>s)&1)a+=(q[4]&0x7F)<<3;lv[s]=(att[s]>=1023)?0:pow(2,-a/64.0);}}
      sub=(sub+1)%3;
      double fbk=p->fb?(h0+h1)*(1<<p->fb)*2*M_PI/128:0;
      double a1=sin(ph[0]+fbk)*lv[0];h0=h1;h1=a1;double o=0,o2,o3;
#define S(s,m) (sin(ph[s]+(m))*lv[s])
      switch(p->alg){
      case 0:o2=S(1,K*a1);o3=S(2,K*o2);o=S(3,K*o3);break;
      case 1:o2=S(1,0);o3=S(2,K*(a1+o2));o=S(3,K*o3);break;
      case 2:o2=S(1,0);o3=S(2,K*o2);o=S(3,K*(a1+o3));break;
      case 3:o2=S(1,K*a1);o3=S(2,0);o=S(3,K*(o2+o3));break;
      case 4:o=S(1,K*a1)+S(3,K*S(2,0));break;
      case 5:o=S(1,K*a1)+S(2,K*a1)+S(3,K*a1);break;
      case 6:o=S(1,K*a1)+S(2,0)+S(3,0);break;
      default:o=a1+S(1,0)+S(2,0)+S(3,0);}
      buf[i]=(float)o;
      for(int s=0;s<4;s++){ph[s]+=2*M_PI*fr*p->mul2[s]*0.5/SR;if(ph[s]>1e4)ph[s]=fmod(ph[s],2*M_PI);}
    }
    fwrite(buf,4,n,stdout);}
  return 0;}
