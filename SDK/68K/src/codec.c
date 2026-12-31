/* LH derived from Ancient / NostalgicPlayer; see LICENSES-LH.md.
   Ultra decoder derived from SonicPlayback desktop (raw LZMA1). */
#include "internal.h"
#if SC_ENABLE_LH || SC_ENABLE_ULTRA
typedef struct {const uint8_t *p;size_t n,pos;int bad;} Input;
static unsigned byte(Input *r){if(r->pos>=r->n){r->bad=1;return 0;}return r->p[r->pos++];}
#if SC_ENABLE_LH
static const uint8_t *take(Input *r,size_t n){const uint8_t *p;if(n>r->n-r->pos){r->bad=1;return NULL;}p=r->p+r->pos;r->pos+=n;return p;}
static uint32_t u32(Input *r){const uint8_t *p=take(r,4);return p?be32(p):0;}
static int tag(Input *r,const char *s){const uint8_t *p=take(r,4);return p&&!memcmp(p,s,4);}
typedef struct {uint16_t frequency,rank,parent,left,right;} Node;
typedef struct {Node tree[633];uint16_t order[633];Input r;unsigned left,byte;} LH;
static unsigned lbits(LH *l,unsigned n){unsigned v=0;while(n--){if(!l->left){l->byte=byte(&l->r);l->left=8;}v=v*2+((l->byte>>--l->left)&1);}return v;}
static void swap16(uint16_t *a,uint16_t *b){uint16_t v=*a;*a=*b;*b=v;}
static void update(LH *l,unsigned code){while(code!=632){Node *a=&l->tree[code];unsigned from=a->rank,to=from;++a->frequency;while(to<632&&a->frequency>l->tree[l->order[to+1]].frequency)++to;if(from!=to){unsigned other=l->order[to];Node *b=&l->tree[other],*p=&l->tree[a->parent],*q=&l->tree[b->parent];swap16(p->left==code?&p->left:&p->right,q->left==other?&q->left:&q->right);swap16(&a->parent,&b->parent);swap16(&a->rank,&b->rank);swap16(&l->order[from],&l->order[to]);}code=a->parent;}++l->tree[632].frequency;}
static int lh_decode(const uint8_t *src,size_t sn,uint8_t *out,size_t n){
 static const unsigned widths[16]={5,5,6,6,6,7,7,7,7,8,8,8,9,9,9,10};unsigned offsets[16]={0};unsigned i;size_t pos=0;LH *l=calloc(1,sizeof *l);if(!l)return 0;l->r=(Input){src,sn,0,0};
 for(i=0;i<317;i++){l->tree[i]=(Node){1,i,317+i/2,0,0};l->order[i]=i;}
 for(i=317;i<=632;i++){unsigned a=2*(i-317),b=a+1;l->tree[i]=(Node){l->tree[a].frequency+l->tree[b].frequency,i,317+i/2,a,b};l->order[i]=i;}
 for(i=1;i<16;i++)offsets[i]=offsets[i-1]+(1u<<widths[i-1]);
 while(pos<n&&!l->r.bad){unsigned code=632;while(code>=317&&!l->r.bad)code=lbits(l,1)?l->tree[code].right:l->tree[code].left;if(l->r.bad||code==316)break;if(l->tree[632].frequency<32768)update(l,code);if(code<256)out[pos++]=(uint8_t)code;else{unsigned g=lbits(l,4),d=offsets[g]+lbits(l,widths[g]),c=code-255;if(!d||d>pos||d>4096||c>n-pos||l->r.bad)break;while(c--){out[pos]=out[pos-d];++pos;}}}
 i=pos==n&&!l->r.bad;free(l);return (int)i;
}
typedef struct {uint8_t *p;size_t n,cap,limit;} Output;
static uint8_t *reserve(Output *o,size_t n){size_t need,cap;uint8_t *p;if(n>o->limit-o->n)return NULL;need=o->n+n;if(need>o->cap){cap=o->cap?o->cap:256;while(cap<need){if(cap>o->limit/2){cap=o->limit;break;}cap*=2;}p=realloc(o->p,cap);if(!p)return NULL;o->p=p;o->cap=cap;}p=o->p+o->n;o->n=need;return p;}
static int append(Output *o,const void *p,size_t n){uint8_t *d;if(!n)return 1;if(!p||!(d=reserve(o,n)))return 0;memcpy(d,p,n);return 1;}
static int append32(Output *o,uint32_t v){uint8_t a[4]={(uint8_t)(v>>24),(uint8_t)(v>>16),(uint8_t)(v>>8),(uint8_t)v};return append(o,a,4);}
static int block(Input *r,Output *o,size_t n){uint32_t len=u32(r);const uint8_t *p=take(r,len);uint8_t *d;if(!len||!p||!(d=reserve(o,n)))return 0;return lh_decode(p,len,d,n);}
static int section(Input *r,Output *o,const char *from,const char *to,unsigned max,unsigned *count){uint32_t n;if(!tag(r,from))return 0;n=u32(r);if(r->bad||n>max)return 0;*count=(unsigned)n;return append(o,to,4)&&append32(o,n);}
uint8_t *sc_unpack_lh(const uint8_t *src,size_t size,size_t limit,size_t *outsize){Input r={src,size,0,0};Output o={NULL,0,0,limit};unsigned n,i;uint32_t sizes[255];static const char *from[]={"@VTB","@TBL","@NST","@YWT","@YAR","@YAF"};static const char *to[]={"OVTB","NTBL","INST","SYWT","SYAR","SYAF"};static const unsigned max[]={1000,65535,255,4096,4096,4096},width[]={16,4,152,128,128,128};
 if(!tag(&r,"@OAR")||!tag(&r,"V1.0")||!append(&o,"SOARV1.0",8)||!section(&r,&o,"@TBL","STBL",64,&n)||!n||!append(&o,take(&r,n*12),n*12))goto fail;
 for(i=0;i<6;i++){
   if(i==3){unsigned j;if(!section(&r,&o,"@D8B","SD8B",255,&n)||!append(&o,take(&r,n*38),n*38))goto fail;for(j=0;j<n;j++){sizes[j]=u32(&r);if(r.bad||sizes[j]>limit||!append32(&o,sizes[j]))goto fail;}for(j=0;j<n;j++)if(sizes[j]&&!block(&r,&o,sizes[j]))goto fail;}
   if(!section(&r,&o,from[i],to[i],max[i],&n)||(n&&!block(&r,&o,(size_t)n*width[i])))goto fail;
 }
 if(r.pos<r.n&&(!tag(&r,"EDAT")||!append(&o,"EDAT",4)||!append(&o,take(&r,20),20)))goto fail;
 if(r.bad||r.pos!=r.n)goto fail;
 *outsize=o.n;return o.p;
fail:free(o.p);return NULL;
}
#endif
#if SC_ENABLE_ULTRA
/* LZMA range model. Fixed properties: lc=3 lp=0 pb=2, 64 KiB window.
   Output buffer itself is dictionary, no second dictionary allocation. */
typedef struct {Input r;uint16_t prob[8220];uint32_t range,code;} LZ;
static void norm(LZ *z){if(z->range<0x01000000u){z->range<<=8;z->code=(z->code<<8)|byte(&z->r);}}
static unsigned bit(LZ *z,unsigned i){uint16_t *p;uint32_t bound;unsigned b;if(i>=8220){z->r.bad=1;return 0;}p=&z->prob[i];bound=(z->range>>11)*(*p);b=z->code>=bound;if(b){z->range-=bound;z->code-=bound;*p=(uint16_t)(*p-(*p>>5));}else{z->range=bound;*p=(uint16_t)(*p+((2048-*p)>>5));}norm(z);return b;}
static unsigned tree(LZ *z,unsigned base,unsigned n,int rev){unsigned m=1,v=0,k;for(k=0;k<n;k++){unsigned b=bit(z,base+m);m=2*m+b;v|=b<<(rev?k:n-1-k);}return v;}
static uint32_t direct(LZ *z,unsigned n){uint32_t v=0;while(n--){unsigned b;z->range>>=1;b=z->code>=z->range;if(b)z->code-=z->range;v=(v<<1)|b;norm(z);}return v;}
static unsigned length(LZ *z,unsigned base,unsigned ps){if(!bit(z,base))return 2+tree(z,base+2+ps*8,3,0);if(!bit(z,base+1))return 10+tree(z,base+34+ps*8,3,0);return 18+tree(z,base+66,8,0);}
static uint32_t distance(LZ *z,unsigned l){unsigned s=tree(z,7600+SC_MIN(l-2,3)*64,6,0),n;uint32_t base;if(s<4)return s;n=s/2-1;base=(uint32_t)(2+(s&1))<<n;if(s<14)return base+tree(z,8000+base-s-1,n,1);return base+(direct(z,n-4)<<4)+tree(z,8200,4,1);}
static uint8_t *unpack_lz(const uint8_t *src,size_t sn,size_t limit,size_t *outsize,const char *magic){LZ *z;uint8_t *out=NULL;uint32_t n,expected,reps[4]={0},a=1,b=0;size_t pos=0;unsigned i,state=0,previous=0;if(sn<21||memcmp(src,magic,8))return NULL;n=be32(src+8);expected=be32(src+12);if(n<8||n>limit)return NULL;z=malloc(sizeof *z);if(!z)return NULL;z->r=(Input){src,sn,16,0};z->range=UINT32_MAX;z->code=0;for(i=0;i<8220;i++)z->prob[i]=1024;if(byte(&z->r)!=0)goto fail;for(i=0;i<4;i++)z->code=(z->code<<8)|byte(&z->r);out=malloc(n);if(!out)goto fail;
 while(!z->r.bad){unsigned ps=(unsigned)pos&3,count;uint32_t d;
   if(!bit(z,state*4+ps)){unsigned base=192+(previous>>5)*768,m=1;if(state>=7){unsigned v,same=1,k;if(reps[0]>=pos||reps[0]>=65536)goto fail;v=out[pos-1-reps[0]];for(k=8;k;k--){unsigned mb=(v>>(k-1))&1,x=bit(z,base+m+(same?(1+mb)*256:0));m=m*2+x;if(x!=mb)same=0;}}else m=256+tree(z,base,8,0);if(pos>=n)goto fail;out[pos++]=(uint8_t)(previous=m-256);state=state<4?0:state<10?state-3:state-6;continue;}
   if(!bit(z,64+state)){count=length(z,6400,ps);d=distance(z,count);if(d==UINT32_MAX){if(count!=2||pos!=n||z->r.bad||z->code||z->r.pos!=sn)goto fail;for(i=0;i<n;i++){a+=out[i];if(a>=65521)a-=65521;b+=a;if(b>=65521)b-=65521;}if(((b<<16)|a)!=expected)goto fail;free(z);*outsize=n;return out;}reps[3]=reps[2];reps[2]=reps[1];reps[1]=reps[0];reps[0]=d;state=state<7?7:10;}
   else{unsigned which=0;if(!bit(z,80+state)){if(!bit(z,128+state*4+ps)){count=1;state=state<7?9:11;}else{count=length(z,7000,ps);state=state<7?8:11;}}else{which=!bit(z,96+state)?1:2+bit(z,112+state);count=length(z,7000,ps);state=state<7?8:11;}d=reps[which];for(i=which;i;i--)reps[i]=reps[i-1];reps[0]=d;}
   if(d>=pos||d>=65536||count>n-pos||z->r.bad)goto fail;
   while(count--){previous=out[pos-1-d];out[pos++]=(uint8_t)previous;}
 }
fail:free(out);free(z);return NULL;
}

uint8_t *sc_unpack_ultra(const uint8_t *src,size_t sn,size_t limit,size_t *outsize){
 uint8_t *p=unpack_lz(src,sn,limit,outsize,"SAULV1.0");
 if(p&&memcmp(p,"SOARV1.0",8)){free(p);return NULL;}return p;
}
uint8_t *sc_unpack_visual(const uint8_t *src,size_t sn,size_t limit,size_t *outsize){
 return unpack_lz(src,sn,limit,outsize,"SAVXV1.0");
}

#endif

#endif
