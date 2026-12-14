/* CSS color conversion. Render target is 8-bit sRGB: clip at paint gamut.
 * Colorimetry: CSS Color 4 D50/Bradford adaptation and D65 sRGB coordinates.
 * https://www.w3.org/TR/css-color-4/  https://www.w3.org/TR/css-color-5/
 */
#include "lilt.h"
#include <math.h>
#include <string.h>
typedef struct { double x,y,z; } V3;
typedef struct { double n; gboolean percent; } Scalar;
static double unit(double v){return CLAMP(v,0.,1.);}
static double to_linear(double x){
    double a=fabs(x);
    return a<=.04045?x/12.92:copysign(pow((a+.055)/1.055,2.4),x);
}
static double to_srgb(double x){return x<=.0031308?12.92*x:1.055*pow(x,1./2.4)-.055;}
static V3 linear_rgb(GdkRGBA v){
    return (V3){to_linear(v.red),to_linear(v.green),to_linear(v.blue)};
}
static V3 linear_to_srgb(V3 v){
    return (V3){to_srgb(v.x),to_srgb(v.y),to_srgb(v.z)};
}
static V3 xyz_d65_to_linear(V3 v){
    return (V3){3.240969942*v.x-1.537383178*v.y-.498610760*v.z,
              -.969243636*v.x+1.875967502*v.y+.041555057*v.z,
               .055630080*v.x-.203976959*v.y+1.056971514*v.z};
}
static V3 xyz_d50_to_d65(V3 v){
    return (V3){.955473421*v.x-.023098455*v.y+.063259243*v.z,
                -.028369709*v.x+1.009995398*v.y+.021041441*v.z,
                 .012314014*v.x-.020507649*v.y+1.330365927*v.z};
}
static V3 p3_to_linear(V3 p){
    return (V3){1.224940176*p.x-.224940176*p.y,
                -.042056955*p.x+1.042056955*p.y,
                -.019637555*p.x-.078636046*p.y+1.098273601*p.z};
}
static double cube(double x){return x*x*x;}
static V3 oklab_to_linear(V3 v){
    double l=cube(v.x+.396337777*v.y+.215803757*v.z);
    double m=cube(v.x-.105561346*v.y-.063854173*v.z);
    double s=cube(v.x-.089484178*v.y-1.291485548*v.z);
    return (V3){4.076741662*l-3.307711591*m+.230969929*s,
                -1.268438005*l+2.609757401*m-.341319396*s,
                -.004196086*l-.703418615*m+1.707614701*s};
}
static V3 linear_to_oklab(V3 v){
    double l=cbrt(.412221471*v.x+.536332536*v.y+.051445993*v.z);
    double m=cbrt(.211903498*v.x+.680699545*v.y+.107396957*v.z);
    double s=cbrt(.088302462*v.x+.281718838*v.y+.629978701*v.z);
    return (V3){.210454255*l+.793617785*m-.004072047*s,
                1.977998495*l-2.428592205*m+.450593710*s,
                .025904037*l+.782771766*m-.808675766*s};
}
static double lab_curve(double t){return t>216./24389?cbrt(t):(24389./27*t+16)/116;}
static double lab_inverse(double t){return t>6./29?cube(t):(116*t-16)*(27./24389);}
static V3 lab_to_linear(V3 v){
    double y=(v.x+16)/116;
    V3 xyz={.964295676*lab_inverse(y+v.y/500),lab_inverse(y),.825104603*lab_inverse(y-v.z/200)};
    return xyz_d65_to_linear(xyz_d50_to_d65(xyz));
}
static V3 linear_to_lab(V3 v){
    /* sRGB to Bradford-adapted D50, then reference white normalization. */
    double x=lab_curve((.436065743*v.x+.385151468*v.y+.143078455*v.z)/.964295676);
    double y=lab_curve(.222493192*v.x+.716887054*v.y+.060619790*v.z);
    double z=lab_curve((.013923904*v.x+.097081286*v.y+.714099359*v.z)/.825104603);
    return (V3){116*y-16,500*(x-y),200*(y-z)};
}
static V3 from_polar(V3 v){
    return (V3){v.x,v.y*cos(v.z*G_PI/180),v.y*sin(v.z*G_PI/180)};
}
static V3 to_polar(V3 v){return (V3){v.x,hypot(v.y,v.z),atan2(v.z,v.y)*180/G_PI};}
static double hue_channel(double hue,double saturation,double light,double n){
    double k=fmod(12+n+hue/30,12);
    return light-saturation*MIN(light,1-light)*CLAMP(MIN(k-3,9-k),-1.,1.);
}
static V3 hsl_color(double h,double s,double l){
    return (V3){hue_channel(h,s,l,0),hue_channel(h,s,l,8),hue_channel(h,s,l,4)};
}
static const char *spaces(const char *s){while(g_ascii_isspace(*s))s++;return s;}
static gboolean scalar(const char **p,Scalar *s,gboolean hue){
    const char *start=spaces(*p);
    char *end;
    if(!strncmp(start,"none",4)){s->n=0;s->percent=FALSE;*p=start+4;return TRUE;}
    if(!g_ascii_isdigit(*start)&&*start!='-'&&*start!='+'&&*start!='.')return FALSE;
    s->n=g_ascii_strtod(start,&end);
    if(end==start||!isfinite(s->n)||fabs(s->n)>1e9)return FALSE;
    s->percent=*end=='%';
    if(s->percent){
        if(hue)return FALSE;
        end++;
    }else if(hue){
        if(!strncmp(end,"turn",4)){s->n*=360;end+=4;}
        else if(!strncmp(end,"grad",4)){s->n*=.9;end+=4;}
        else if(!strncmp(end,"deg",3))end+=3;
        else if(!strncmp(end,"rad",3)){s->n*=180/G_PI;end+=3;}
        s->n=fmod(s->n,360);if(s->n<0)s->n+=360;
    }
    *p=end;return TRUE;
}
static double scaled(Scalar s,double full){return s.n*(s.percent?full*.01:1);}
static gboolean components(const char *args,int hue,gboolean allow_commas,Scalar *a){
    gboolean csv=FALSE;
    for(int i=0;i<3;i++){
        if(i){
            const char *next=spaces(args);
            if(i==1)csv=allow_commas&&*next==',';
            if(csv){if(*next!=',')return FALSE;next++;}
            else if(next==args)return FALSE;
            args=next;
        }
        if(!scalar(&args,a+i,i==hue))return FALSE;
    }
    args=spaces(args);
    a[3]=(Scalar){1,FALSE};
    if(*args==(csv?',':'/')){
        args++;if(!scalar(&args,&a[3],FALSE))return FALSE;
    }
    if(csv&&hue<0&&(a[0].percent!=a[1].percent||a[1].percent!=a[2].percent))return FALSE;
    return !*spaces(args);
}
static gboolean finish(V3 c,double alpha,GdkRGBA *out){
    if(!isfinite(c.x+c.y+c.z+alpha))return FALSE;
    *out=(GdkRGBA){unit(c.x),unit(c.y),unit(c.z),unit(alpha)};
    return TRUE;
}
static gboolean channels(const char *name,char *args,GdkRGBA *out){
    gboolean hsl=!strcmp(name,"hsl")||!strcmp(name,"hsla");
    gboolean hwb=!strcmp(name,"hwb"),rgb=!strcmp(name,"rgb")||!strcmp(name,"rgba");
    gboolean polar=!strcmp(name,"lch")||!strcmp(name,"oklch");
    gboolean ok=!strcmp(name,"oklab")||!strcmp(name,"oklch");
    char *space=NULL;
    if(!strcmp(name,"color")){
        space=args;
        while(*args&&!g_ascii_isspace(*args))args++;
        if(!*args)return FALSE;
        *args++=0;
    }
    Scalar a[4];
    if(!components(args,hsl||hwb?0:polar?2:-1,hsl||rgb,a))return FALSE;
    double alpha=scaled(a[3],1);
    V3 v;
    if(rgb){
        v=(V3){scaled(a[0],255)/255,scaled(a[1],255)/255,scaled(a[2],255)/255};
    }else if(hsl||hwb){
        double h=a[0].n,s=unit(a[1].n/100),l=unit(a[2].n/100);
        if(hsl)v=hsl_color(h,s,l);
        else if(s+l>=1){double gray=s/(s+l);v=(V3){gray,gray,gray};}
        else{
            v=hsl_color(h,1,.5);double span=1-s-l;v=(V3){s+v.x*span,s+v.y*span,s+v.z*span};
        }
    }else if(polar||ok||!strcmp(name,"lab")){
        double max=ok?1:100,ab=ok?.4:125;
        v=(V3){CLAMP(scaled(a[0],max),0,max),scaled(a[1],polar&&!ok?150:ab),scaled(a[2],ab)};
        if(polar){v.y=MAX(0,v.y);v=from_polar(v);}
        v=linear_to_srgb(ok?oklab_to_linear(v):lab_to_linear(v));
    }else if(space){
        v=(V3){scaled(a[0],1),scaled(a[1],1),scaled(a[2],1)};
        if(!strcmp(space,"srgb"))return finish(v,alpha,out);
        if(!strcmp(space,"display-p3")||!strcmp(space,"display-p3-linear")){
            if(!strcmp(space,"display-p3"))v=(V3){to_linear(v.x),to_linear(v.y),to_linear(v.z)};
            v=p3_to_linear(v);
        }else if(!strcmp(space,"xyz")||!strcmp(space,"xyz-d65"))v=xyz_d65_to_linear(v);
        else if(!strcmp(space,"xyz-d50"))v=xyz_d65_to_linear(xyz_d50_to_d65(v));
        else if(strcmp(space,"srgb-linear"))return FALSE;
        v=linear_to_srgb(v);
    }else return FALSE;
    return finish(v,alpha,out);
}
/* Split nested color functions only at outer commas; cap nesting and size
 * at the parser boundary before calling this routine. */
static int parts(char *p,char **values,int max){
    int level=0,count=0;
    while(p){
        if(count==max)return -1;
        char *q=p;
        for(;*q;q++){
            if(*q=='(')level++;
            if(*q==')'&&--level<0)return -1;
            if(*q==','&&!level)break;
        }
        if(*q)*q++=0;else q=NULL;
        values[count++]=g_strstrip(p);p=q;
    }
    return level?-1:count;
}
static gboolean parse(char *s,const GdkRGBA *current,GdkRGBA *out,unsigned dep);
static gboolean color_weight(char *s,double *weight){
    *weight=-1;
    const char *it=s;
    if(g_ascii_isdigit(*s)||*s=='.'||*s=='+'||*s=='-'){
        Scalar num;
        if(!scalar(&it,&num,FALSE)||!num.percent||!g_ascii_isspace(*it))return FALSE;
        *weight=num.n*.01;memmove(s,spaces(it),strlen(spaces(it))+1);
    }else if(g_str_has_suffix(s,"%")){
        char *q=s+strlen(s)-1;
        while(q>s&&!g_ascii_isspace(*q))q--;
        if(q==s)return FALSE;
        it=q;Scalar num;
        if(!scalar(&it,&num,FALSE)||*it||!num.percent)return FALSE;
        *weight=num.n*.01;*q=0;g_strstrip(s);
    }else return TRUE;
    return *weight>=0&&*weight<=1;
}
static gboolean mix_colors(char *args,const GdkRGBA *current,GdkRGBA *out,unsigned dep){
    char *list[3];
    if(parts(args,list,3)!=3||!g_str_has_prefix(list[0],"in "))return FALSE;
    const char *space=spaces(list[0]+3);
    gboolean gamma=!strcmp(space,"srgb"),linear=!strcmp(space,"srgb-linear");
    gboolean polar=!strcmp(space,"lch")||!strcmp(space,"oklch");
    gboolean ok=!strcmp(space,"oklab")||!strcmp(space,"oklch");
    if(!gamma&&!linear&&!polar&&!ok&&strcmp(space,"lab"))return FALSE;
    GdkRGBA c[2];V3 box[2];double w[2];
    for(int i=0;i<2;i++){
        if(!color_weight(list[i+1],w+i)||!parse(list[i+1],current,c+i,dep+1))return FALSE;
        if(gamma)box[i]=(V3){c[i].red,c[i].green,c[i].blue};
        else{
            box[i]=linear_rgb(c[i]);
            if(!linear)box[i]=ok?linear_to_oklab(box[i]):linear_to_lab(box[i]);
            if(polar)box[i]=to_polar(box[i]);
        }
    }
    if(w[0]<0)w[0]=w[1]<0?.5:1-w[1];
    if(w[1]<0)w[1]=1-w[0];
    double total=w[0]+w[1];if(total<=0)return FALSE;
    double f=w[1]/total,a=(1-f)*c[0].alpha+f*c[1].alpha;
    if(a<=0){*out=(GdkRGBA){0};return TRUE;}
    double t=f*c[1].alpha/a;
    V3 v={box[0].x*(1-t)+box[1].x*t,box[0].y*(1-t)+box[1].y*t,box[0].z*(1-t)+box[1].z*t};
    if(polar){
        if(box[0].y<.0001)box[0].z=box[1].z;
        if(box[1].y<.0001)box[1].z=box[0].z;
        v.z=box[0].z+f*remainder(box[1].z-box[0].z,360);
        v=from_polar(v);
    }
    if(!gamma){
        if(!linear)v=ok?oklab_to_linear(v):lab_to_linear(v);
        v=linear_to_srgb(v);
    }
    return finish(v,a*MIN(total,1),out);
}
static gboolean parse(char *s,const GdkRGBA *current,GdkRGBA *out,unsigned dep){
    if(dep>=8||!*s)return FALSE;
    if(!strcmp(s,"currentcolor")){if(!current)return FALSE;*out=*current;return TRUE;}
    if(!strcmp(s,"transparent")){*out=(GdkRGBA){0};return TRUE;}
    if(*s=='#'){
        size_t len=strlen(++s);
        if(len!=3&&len!=4&&len!=6&&len!=8)return FALSE;
        size_t step=len>4?2:1;
        int channels[4]={0,0,0,255};
        for(size_t i=0;i<len;i+=step){
            int a=g_ascii_xdigit_value(s[i]),b=g_ascii_xdigit_value(s[i+step-1]);
            if(a<0||b<0)return FALSE;
            channels[i/step]=a*16+b;
        }
        *out=(GdkRGBA){channels[0]/255.,channels[1]/255.,channels[2]/255.,channels[3]/255.};
        return TRUE;
    }
    char *open=strchr(s,'(');
    if(!open){
        if(!strcmp(s,"buttonborder")||!strcmp(s,"threeddarkshadow")||!strcmp(s,"windowframe")||
           !strcmp(s,"buttonshadow")||!strcmp(s,"threedshadow")||!strcmp(s,"windowtext")||
           !strcmp(s,"canvastext")||!strcmp(s,"buttontext")||!strcmp(s,"fieldtext"))s="black";
        if(!strcmp(s,"canvas")||!strcmp(s,"window")||!strcmp(s,"field"))s="white";
        if(!strcmp(s,"rebeccapurple"))s="#663399";
        if(!strcmp(s,"buttonface"))s="#efefef";
        if(!strcmp(s,"highlight"))s="#3367d6";
        if(!strcmp(s,"highlighttext"))s="white";
        if(!strcmp(s,"linktext"))s="#0000ee";
        if(!strcmp(s,"visitedtext"))s="#551a8b";
        GdkRGBA c;
        if(!gdk_rgba_parse(&c,s)||!isfinite(c.red+c.green+c.blue+c.alpha))return FALSE;
        *out=c;return TRUE;
    }
    if(!g_str_has_suffix(s,")"))return FALSE;
    s[strlen(s)-1]=0;*open++=0;g_strstrip(open);
    if(!strcmp(s,"color-mix"))return mix_colors(open,current,out,dep);
    if(!strcmp(s,"light-dark")){
        char *box[2];GdkRGBA unused;
        return parts(open,box,2)==2&&parse(box[1],current,&unused,dep+1)&&parse(box[0],current,out,dep+1);
    }
    if(!strcmp(s,"contrast-color")){
        GdkRGBA c;
        if(!parse(open,current,&c,dep+1))return FALSE;
        V3 t=linear_rgb(c);double y=.2126*t.x+.7152*t.y+.0722*t.z;
        double contrast=(y+.05)/.05>1.05/(y+.05)?0:1;
        *out=(GdkRGBA){contrast,contrast,contrast,1};return TRUE;
    }
    return channels(s,open,out);
}
gboolean css_color(const char *text,const GdkRGBA *current,GdkRGBA *out){
    if(!text||strlen(text)>2048)return FALSE;
    char *s=g_ascii_strdown(text,-1);
    gboolean ok=parse(g_strstrip(s),current,out,0);
    g_free(s);return ok;
}
