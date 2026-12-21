#include "revox_dsp.h"
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <string.h>
#define LEN (20*48000+1200)
static int16_t tape[LEN]; static revox_t R;
static void wav(const char *fn, float *L, float *Rr, int n){ FILE*f=fopen(fn,"wb"); int ds=n*4,v; fwrite("RIFF",1,4,f);v=36+ds;fwrite(&v,4,1,f);fwrite("WAVEfmt ",1,8,f);v=16;fwrite(&v,4,1,f);short s=1;fwrite(&s,2,1,f);s=2;fwrite(&s,2,1,f);v=48000;fwrite(&v,4,1,f);v=192000;fwrite(&v,4,1,f);s=4;fwrite(&s,2,1,f);s=16;fwrite(&s,2,1,f);fwrite("data",1,4,f);fwrite(&ds,4,1,f);
 for(int i=0;i<n;i++){short a=(short)fmaxf(-32767,fminf(32767,L[i]*32767)),b=(short)fmaxf(-32767,fminf(32767,Rr[i]*32767));fwrite(&a,2,1,f);fwrite(&b,2,1,f);} fclose(f);}
static void run(float *in,float *L,float *Rr,int n,float t,float fb){
  revox_init(&R,tape,LEN); for(int i=0;i<n;i+=16){ revox_set(&R,t,fb); if(!revox_ready(&R)){for(int k=0;k<16;k++)L[i+k]=Rr[i+k]=0;continue;} for(int k=0;k<16;k++) revox_tick(&R,in[i+k],&L[i+k],&Rr[i+k]); } }
int main(void){
  int N=48000*40; float *in=calloc(N,4),*L=calloc(N,4),*Rr=calloc(N,4);
  /* 1. burst of 220 Hz at t=0.1 s, loop 1.5 s: measure level each pass */
  for(float fb=0.5f;fb<=1.01f;fb+=0.25f){
    memset(in,0,N*4); for(int i=4800;i<4800+12000;i++) in[i]=0.5f*sinf(2*3.14159f*220*i/48000.f);
    run(in,L,Rr,N,0,fb);
    printf("fb %.2f pass rms:",fb); float pk=0;
    for(int p=1;p<=12;p++){ int s=4800+(int)(p*1.5f*48000); double e=0; for(int i=s;i<s+12000&&i<N;i++) e+=L[i]*L[i]; printf(" %.3f",sqrt(e/12000)); }
    for(int i=0;i<N;i++) if(fabsf(L[i])>pk) pk=fabsf(L[i]); printf("  peak %.2f nan %d\n",pk,isnan(L[N-1]));
  }
  /* 2. continuous loud noise at max fb: bounded? */
  srand(3); for(int i=0;i<N;i++) in[i]=(rand()/(float)RAND_MAX*2-1);
  run(in,L,Rr,N,0.2f,1); float pk=0; for(int i=0;i<N;i++) if(fabsf(L[i])>pk) pk=fabsf(L[i]); printf("full-scale noise, max fb: peak %.2f\n",pk);
  /* 3. demo: sparse plucked notes, ~4.5 s loop, fb .9 */
  memset(in,0,N*4); float notes[]={220,277.2f,329.6f,415.3f,246.9f,370,293.7f};
  for(int n=0;n<7;n++){ int st=48000/5+n*48000*3/2+ (n%3)*7000; float f=notes[n];
    for(int i=0;i<30000&&st+i<N;i++){ float ph=fmodf(i*f/48000.f,1.f); in[st+i]+=(sinf(6.2832f*ph)+0.3f*sinf(12.566f*ph))*0.35f*expf(-i/9000.f);} }
  run(in,L,Rr,N,0.4f,0.9f);
  for(int i=0;i<N;i++){L[i]=0.6f*in[i]+0.8f*L[i];Rr[i]=0.6f*in[i]+0.8f*Rr[i];}
  wav("revox_demo.wav",L,Rr,N);
  return 0; }
