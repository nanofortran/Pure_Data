#include "m_pd.h"
#include "hex_history.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

static t_class *hexHistoryCore_class;
typedef struct _hexHistoryCore {
    t_object obj;
    int instance, busy;
    double aperture;
    hh_history history;
    t_symbol *sensor, *stamp;
    t_outlet *rows, *status;
} t_hexHistoryCore;

/* Standard Pd receive symbols and IEM canvas messages; no private Tk API. */
static void send_gui(t_hexHistoryCore *x,const char *suffix,t_symbol *sel,int argc,t_atom *a) {
    if(!x->instance) return;
    char name[100]; snprintf(name,sizeof name,"%d-%s",x->instance,suffix);
    t_symbol *s=gensym(name);
    if(s->s_thing) pd_typedmess(s->s_thing,sel,argc,a);
}
static void color(t_hexHistoryCore *x,int col,int line,const char *part,const char *bg,const char *fg) {
    char key[60]; snprintf(key,sizeof key,"c%d-l%d-%s",col,line,part);
    t_atom a[3]; SETSYMBOL(a,gensym(bg)); SETSYMBOL(a+1,gensym(fg)); SETSYMBOL(a+2,gensym(fg));
    send_gui(x,key,gensym("color"),3,a);
}
static void label(t_hexHistoryCore *x,const char *key,const char *s) {
    t_atom a; SETSYMBOL(&a,gensym(s)); send_gui(x,key,gensym("label"),1,&a);
}
static void draw(t_hexHistoryCore *x,int col,const hh_hex *h) {
    const char *white="#f5f5f5", *black="#212121", *gray="#d3d3d3", *blue="#216b9a";
    char key[60], buf[32];
    for(int k=0;k<6;k++) {
        int s=h->state[k]; const char *ink=s<0?gray:(s>=2?blue:black);
        color(x,col,k,"left",ink,ink);
        color(x,col,k,"right",ink,ink);
        const char *mid=(s>=0&&(s&1))?ink:white;
        color(x,col,k,"mid",mid,mid);
        snprintf(key,sizeof key,"c%d-l%d-mark",col,k);
        const char *mark=s<0?"?":s==2?"x":s==3?"o":"empty";
        label(x,key,mark);
    }
    snprintf(key,sizeof key,"c%d-packed",col);
    if(h->packed<0) snprintf(buf,sizeof buf,"--");
    else snprintf(buf,sizeof buf,"%d",h->packed);
    label(x,key,buf);
    snprintf(key,sizeof key,"c%d-center",col);
    if(x->history.count) snprintf(buf,sizeof buf,"%.1f",h->center+1);
    else snprintf(buf,sizeof buf,"--");
    label(x,key,buf);
}
static void report(t_hexHistoryCore *x) {
    if(x->busy) return;
    x->busy=1;
    hh_hex hex[HH_COLUMNS]; hh_series(&x->history,x->aperture,hex);
    char buf[160];
    snprintf(buf,sizeof buf,"%s | %d strikes | aperture %.1f / %.1f",
        x->sensor->s_name,x->history.count, x->aperture,hex[0].aperture);
    label(x,"source",buf);
    label(x,"stamp",x->stamp->s_name);
    for(int i=0;i<HH_COLUMNS;i++) draw(x,i,&hex[i]);
    t_atom status[5];
    SETSYMBOL(status,x->sensor); SETSYMBOL(status+1,x->stamp);
    SETFLOAT(status+2,x->history.count); SETFLOAT(status+3,x->aperture);
    SETFLOAT(status+4,hex[0].aperture);
    outlet_anything(x->status,gensym("snapshot"),5,status);
    for(int i=0;i<HH_COLUMNS;i++) {
        hh_hex *h=&hex[i]; t_atom a[28];
        SETFLOAT(a,i); SETFLOAT(a+1,h->center); SETFLOAT(a+2,h->packed); SETFLOAT(a+3,h->mask);
        for(int k=0;k<6;k++) {
            SETFLOAT(a+4+k,h->state[k]); SETFLOAT(a+10+k,h->initial[k]);
            SETFLOAT(a+16+k,h->resolved[k]); SETFLOAT(a+22+k,h->support[k]);
        }
        outlet_anything(x->rows,gensym("hex"),28,a);
    }
    outlet_anything(x->status,gensym("done"),0,0);
    x->busy=0;
}
static void error(t_hexHistoryCore *x,const char *code) {
    t_atom a; SETSYMBOL(&a,gensym(code));
    label(x,"notice",code);
    outlet_anything(x->status,gensym("error"),1,&a);
}
static int parse_history(t_hexHistoryCore *x,int argc,t_atom *a,t_symbol *sensor,t_symbol *stamp) {
    if(x->busy) return 0;
    if(argc>HH_MAX) {error(x,"too_many_strikes"); return 0;}
    int values[HH_MAX];
    for(int i=0;i<argc;i++) {
        if(a[i].a_type!=A_FLOAT) {error(x,"invalid_strike");return 0;}
        double v=atom_getfloat(a+i);
        if(!isfinite(v)||v<1||v>6||floor(v)!=v) {error(x,"invalid_strike");return 0;}
        values[i]=(int)v;
    }
    if(!hh_set(&x->history,values,argc)) {error(x,"invalid_history");return 0;}
    x->sensor=sensor; x->stamp=stamp;
    label(x,"notice","snapshot_loaded");
    report(x); return 1;
}
static void history(t_hexHistoryCore *x,t_symbol *s,int argc,t_atom *a) {
    (void)s; parse_history(x,argc,a,gensym("manual"),gensym("--"));
}
static void snapshot(t_hexHistoryCore *x,t_symbol *s,int argc,t_atom *a) {
    (void)s;
    if(x->busy) return;
    if(argc<3||a[0].a_type!=A_SYMBOL||a[1].a_type!=A_SYMBOL||a[2].a_type!=A_FLOAT||
       atom_getfloat(a+2)!=argc-3) {error(x,"invalid_snapshot");return;}
    parse_history(x,argc-3,a+3,atom_getsymbol(a),atom_getsymbol(a+1));
}
static void window(t_hexHistoryCore *x,t_floatarg f) {
    if(x->busy) return;
    if(!isfinite(f)||f<6||f>100) {error(x,"window_out_of_range");return;}
    x->aperture=f; t_atom a; SETFLOAT(&a,f); send_gui(x,"window-r",gensym("set"),1,&a);
    report(x);
}
static void clear(t_hexHistoryCore *x) {
    if(x->busy) return;
    hh_set(&x->history,NULL,0);x->sensor=gensym("empty");x->stamp=gensym("--");
    label(x,"notice","cleared");report(x);
}
static void demo(t_hexHistoryCore *x) {
    if(x->busy) return;
    /* Deterministic synthetic fixture, not netChimes readings. */
    static const int demo_seq[]={
      1,2,3,4,5,6,5,6,1,2,1,2,3,5,4,4,6,3,1,2,6,5,4,3,2,
      1,3,2,4,6,5,1,2,3,4,3,2,5,6,1,2,2,2,5,3,4,6,5,4,1,
      2,3,5,4,6,1,2,6,5,4,3,4,5,6,2,1,2,3,4,5,1,2,3,6,5,
      4,3,2,1,6,5,4,3,2,1,4,5,6,5,3,1,2,3,4,6,5,2,1,6,4};
    hh_set(&x->history,demo_seq,sizeof demo_seq/sizeof demo_seq[0]);
    x->sensor=gensym("DEMO");x->stamp=gensym("synthetic_not_network");
    label(x,"notice","demo_loaded");report(x);
}
static int gui_bound(t_hexHistoryCore *x,const char *key) {
    char name[100]; snprintf(name,sizeof name,"%d-%s",x->instance,key);
    return gensym(name)->s_thing!=NULL;
}
static void gui_check(t_hexHistoryCore *x) {
    if(x->busy) return;
    int bound=0,total=0;
    char key[64];
    const char *parts[]={"left","mid","right","mark"};
    for(int i=0;i<HH_COLUMNS;i++) {
        for(int k=0;k<HH_LINES;k++) for(int p=0;p<4;p++) {
            snprintf(key,sizeof key,"c%d-l%d-%s",i,k,parts[p]);
            bound+=gui_bound(x,key);total++;
        }
        snprintf(key,sizeof key,"c%d-packed",i);bound+=gui_bound(x,key);total++;
        snprintf(key,sizeof key,"c%d-center",i);bound+=gui_bound(x,key);total++;
    }
    const char *other[]={"source","stamp","notice","window-r","sensor-r","connection"};
    for(int i=0;i<6;i++){bound+=gui_bound(x,other[i]);total++;}
    t_atom a[2];SETFLOAT(a,bound);SETFLOAT(a+1,total);
    outlet_anything(x->status,gensym("gui"),2,a);
}
static void bridge_error(t_hexHistoryCore *x,t_symbol *s) {error(x,s->s_name);}
static void *new_core(t_floatarg f) {
    t_hexHistoryCore *x=(t_hexHistoryCore*)pd_new(hexHistoryCore_class);
    x->instance=(int)f; x->busy=0; x->aperture=24;
    memset(&x->history,0,sizeof x->history);x->sensor=gensym("empty");x->stamp=gensym("--");
    x->rows=outlet_new(&x->obj,&s_anything); x->status=outlet_new(&x->obj,&s_anything);
    return x;
}
void hexHistoryCore_setup(void) {
    hexHistoryCore_class=class_new(gensym("hexHistoryCore"),(t_newmethod)new_core,0,
        sizeof(t_hexHistoryCore),CLASS_DEFAULT,A_DEFFLOAT,0);
    class_addbang(hexHistoryCore_class,(t_method)report);
    class_addmethod(hexHistoryCore_class,(t_method)history,gensym("history"),A_GIMME,0);
    class_addmethod(hexHistoryCore_class,(t_method)snapshot,gensym("snapshot"),A_GIMME,0);
    class_addmethod(hexHistoryCore_class,(t_method)window,gensym("window"),A_FLOAT,0);
    class_addmethod(hexHistoryCore_class,(t_method)clear,gensym("clear"),0);
    class_addmethod(hexHistoryCore_class,(t_method)demo,gensym("demo"),0);
    class_addmethod(hexHistoryCore_class,(t_method)gui_check,gensym("gui"),0);
    class_addmethod(hexHistoryCore_class,(t_method)bridge_error,gensym("error"),A_SYMBOL,0);
}
