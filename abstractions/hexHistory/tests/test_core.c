#include "hex_history.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
static void close_to(double a,double b) {assert(fabs(a-b)<1e-9);}
int main(void) {
    hh_history h={0};
    hh_hex r, series[HH_COLUMNS];
    assert(hh_set(&h,NULL,0));
    hh_eval(&h,.5,24,&r);
    assert(r.mask==0 && r.packed==-1 && r.aperture==0);
    for(int i=0;i<6;i++) assert(r.state[i]==-1 && r.initial[i]==-1);
    const int rising[]={2,4,4,4,6};
    assert(hh_set(&h,rising,5));
    assert(h.state[0]==-1 && h.state[4]==-1);
    for(int i=1;i<4;i++) assert(h.state[i]==1);
    hh_eval(&h,.5,100,&r);
    assert(r.mask==(1<<3) && r.state[3]==1 && r.support[3]==3);
    close_to(r.initial[3],1); close_to(r.resolved[3],1);
    const int reversing[]={2,4,4,4,1};
    assert(hh_set(&h,reversing,5));
    for(int i=1;i<4;i++) assert(h.state[i]==3);
    hh_eval(&h,.5,6,&r);
    close_to(r.initial[3],1);close_to(r.resolved[3],0);
    const int falling[]={5,4,2};
    assert(hh_set(&h,falling,3)); assert(h.state[1]==0);
    const int valley[]={5,1,2};
    assert(hh_set(&h,valley,3));assert(h.state[1]==2);
    const int dwell[]={4,4,4,4};
    assert(hh_set(&h,dwell,4));
    for(int i=0;i<4;i++) assert(h.state[i]==-1);
    const int bad[]={1,7,2};
    assert(!hh_set(&h,bad,3));assert(h.count==4 && h.strike[0]==4);
    assert(!hh_set(&h,NULL,1)); assert(!hh_set(&h,bad,101));
    const int full[]={3,1,2,3,4,5,6,3};
    assert(hh_set(&h,full,8));
    hh_eval(&h,.5,8,&r);
    assert(r.mask==63); assert(r.state[0]==2 && r.state[5]==3);
    assert(r.packed==(2+4+16+64+256+3072));
    for(int i=1;i<5;i++) assert(r.state[i]==1);
    hh_series(&h,100,series);
    for(int i=1;i<HH_COLUMNS;i++) {
        assert(series[i].packed==series[0].packed);
        close_to(series[i].center,3.5);
    }
    hh_series(&h,6,series);
    close_to(series[0].center,2.5);close_to(series[HH_COLUMNS-1].center,4.5);
    for(int i=1;i<HH_COLUMNS;i++) assert(series[i].center>series[i-1].center);
    /* Tie: symmetric occurrences of line 3 with opposite stable states. */
    const int tie[]={1,3,5,3,1};
    hh_set(&h,tie,5);hh_eval(&h,.5,5,&r);
    close_to(r.initial[2],.5);close_to(r.resolved[2],.5);assert(r.state[2]==1);
    /* All 4^6 packed possibilities aren't attainable under the contour;
       verify every random snapshot respects mask and endpoint line constraints. */
    unsigned rng=12345;
    for(int n=0;n<=100;n++) {
        int a[100];for(int i=0;i<n;i++) {rng=rng*1664525u+1013904223u;a[i]=1+(rng%6);}
        assert(hh_set(&h,a,n));
        for(int width=6;width<=100;width+=7) {
            hh_series(&h,width,series);
            for(int i=0;i<HH_COLUMNS;i++) {
                hh_hex *z=series+i;
                int pack=0,mask=0;
                for(int j=0;j<6;j++) if(z->state[j]>=0) {
                    assert(z->support[j]>0 && z->state[j]<=3);
                    assert(z->initial[j]>=0 && z->initial[j]<=1);
                    assert(z->resolved[j]>=0 && z->resolved[j]<=1);
                    mask|=1<<j;pack|=z->state[j]<<(2*j);
                }
                assert(z->state[0]==-1||z->state[0]==2);
                assert(z->state[5]==-1||z->state[5]==3);
                assert(z->mask==mask && z->packed==(mask==63?pack:-1));
            }
        }
    }
    puts("hexHistory core: contour, repeats, masks, packing, Hann, ties and bounds PASS");
    return 0;
}
