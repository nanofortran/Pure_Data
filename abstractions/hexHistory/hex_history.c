#include "hex_history.h"
#include <math.h>
#include <string.h>
#define HH_PI 3.1415926535897932384626433832795
static double clamp(double d, double lo, double hi) {
    if (!isfinite(d)) return lo;
    return d < lo ? lo : d > hi ? hi : d;
}
int hh_set(hh_history *h, const int *a, int n) {
    if (!h || n < 0 || n > HH_MAX || (n && !a)) return 0;
    for (int i=0; i<n; ++i) if (a[i]<1 || a[i]>6) return 0;
    hh_history tmp = {0};
    tmp.count=n;
    for (int i=0; i<n; ++i) { tmp.strike[i]=a[i]; tmp.state[i]=-1; }
    /* Every member of a run shares its arrival/departure contour.
       The two endpoint runs are unclassified, never circularly joined. */
    for (int start=0; start<n;) {
        int end=start+1;
        while (end<n && a[end]==a[start]) ++end;
        if(start>0 && end<n) {
            int b=(a[start]>a[start-1]), e=(a[end]>a[start]);
            int q=b+2*(b^e);
            for(int i=start;i<end;++i) tmp.state[i]=q;
        }
        start=end;
    }
    *h=tmp;
    return 1;
}
void hh_eval(const hh_history *h, double position, double aperture, hh_hex *o) {
    memset(o,0,sizeof *o);
    o->packed=-1;
    for(int k=0;k<HH_LINES;++k) { o->state[k]=-1; o->initial[k]=o->resolved[k]=-1; }
    int n=h->count;
    if(!n) return;
    /* Treat observations as unit-spaced cells with outer edges -0.5 and n-0.5.
       Full aperture n has exactly one legal centre and can weight both end cells. */
    double width=clamp(aperture,1,n), half=width/2.;
    double c=half-.5+clamp(position,0,1)*(n-width);
    o->aperture=width; o->center=c;
    double sum[HH_LINES]={0}, p[HH_LINES]={0}, q[HH_LINES]={0};
    for(int i=0;i<n;++i) {
        int state=h->state[i]; if(state<0) continue;
        double dist=fabs(i-c);
        if(dist>=half) continue;
        double w=.5*(1+cos(HH_PI*dist/half));
        if(w<=1e-12) continue;
        int k=h->strike[i]-1, b=state&1, e=b^((state>>1)&1);
        sum[k]+=w; p[k]+=w*b; q[k]+=w*e; o->support[k]++;
    }
    int pack=0;
    for(int k=0;k<HH_LINES;++k) if(sum[k]>0) {
        o->initial[k]=p[k]/sum[k]; o->resolved[k]=q[k]/sum[k];
        /* Numeric tolerance makes the proposed exact tie consistently solid. */
        int b=(o->initial[k]>=.5-1e-12), e=(o->resolved[k]>=.5-1e-12);
        int s=b+2*(b^e); o->state[k]=s;
        o->mask|=1<<k; pack|=s<<(2*k);
    }
    if(o->mask==63) o->packed=pack;
}
void hh_series(const hh_history *h, double aperture, hh_hex out[HH_COLUMNS]) {
    for(int i=0;i<HH_COLUMNS;++i)
        hh_eval(h,(double)i/(HH_COLUMNS-1),aperture,&out[i]);
}
