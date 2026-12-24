// SPDX-License-Identifier: GPL-2.0-or-later
// Fill memory with patterns that depend on the address, wait a little, compare. N threads, G gigabytes, S seconds.
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
static size_t words; static time_t end; static long errors, rounds;
static uint64_t mix(uint64_t x){x^=x>>33;x*=0xff51afd7ed558ccdULL;x^=x>>33;x*=0xc4ceb9fe1a85ec53ULL;return x^x>>33;}
static void *work(void *a){uint64_t id=(uint64_t)a,*m=malloc(words*8);if(!m)return 0;
 for(uint64_t r=0;time(0)<end;r++){uint64_t k=mix(id*1000+r);
  for(size_t i=0;i<words;i++)m[i]=mix(i+k);
  for(int p=0;p<2;p++)for(size_t i=0;i<words;i++){uint64_t w=mix(i+k);if(p)w=~w;if(m[i]!=w){uint64_t got=m[i],again=((volatile uint64_t*)m)[i];
    if(__sync_fetch_and_add(&errors,1)<10)printf("ERROR thread %lu %p: wanted %016lx got %016lx, read again %016lx, bits %016lx\n",id,(void*)&m[i],w,got,again,got^w);}
    if(!p)m[i]=~w;}
  __sync_fetch_and_add(&rounds,1);}
 return 0;}
int main(int c,char**v){int n=atoi(v[1]);words=(size_t)(atof(v[2])*(1<<30))/8/n;end=time(0)+atoi(v[3]);pthread_t t[64];
 for(long i=0;i<n;i++)pthread_create(&t[i],0,work,(void*)i);for(int i=0;i<n;i++)pthread_join(t[i],0);
 printf("%d threads, %s GB, %ld rounds, %ld errors\n",n,v[2],rounds,errors);return errors!=0;}
