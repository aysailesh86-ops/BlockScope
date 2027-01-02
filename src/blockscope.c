#define _FILE_OFFSET_BITS 64
#include <errno.h>
#include <inttypes.h>
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define VERSION "2.0.0"
typedef struct { uint64_t hash, pos; size_t first,len,count,next; } Entry;
typedef struct { size_t total,unique,duplicate,groups,boundary; uint64_t redundant; } Report;
static uint64_t hash_data(const unsigned char*p,size_t n){uint64_t h=UINT64_C(14695981039346656037);for(size_t i=0;i<n;i++){h^=p[i];h*=UINT64_C(1099511628211);}return h;}
static size_t slot(uint64_t h,size_t m){h^=h>>30;h*=UINT64_C(0xbf58476d1ce4e5b9);h^=h>>27;h*=UINT64_C(0x94d049bb133111eb);h^=h>>31;return(size_t)h&m;}
static int equal_spool(FILE*f,uint64_t pos,const unsigned char*p,size_t n,unsigned char*t){if(pos>(uint64_t)LONG_MAX||fseek(f,(long)pos,SEEK_SET))return 0;return fread(t,1,n,f)==n&&!memcmp(t,p,n);}
static void js(const char*s){putchar('"');for(const unsigned char*p=(const unsigned char*)s;*p;p++){switch(*p){case '"':fputs("\\\"",stdout);break;case '\\':fputs("\\\\",stdout);break;case '\n':fputs("\\n",stdout);break;case '\r':fputs("\\r",stdout);break;case '\t':fputs("\\t",stdout);break;default:if(*p<32)printf("\\u%04x",*p);else putchar(*p);}}putchar('"');}
static void csvs(const char*s){putchar('"');for(;*s;s++){if(*s=='"')putchar('"');putchar(*s);}putchar('"');}
static int analyze(FILE*in,uint64_t size,size_t bs,int wrap,int mode,Report*r,FILE*sp,FILE*dp){
memset(r,0,sizeof(*r));uint64_t nb=1+(size-1)/bs;if(nb>(uint64_t)SIZE_MAX/2)return 0;size_t blocks=(size_t)nb,cap=16;size_t buffer_size=bs<(size_t)size?bs:(size_t)size;while(cap<blocks*2){if(cap>SIZE_MAX/2)return 0;cap*=2;}
if(cap>SIZE_MAX/sizeof(size_t)||blocks>SIZE_MAX/sizeof(Entry))return 0;
size_t*tab=calloc(cap,sizeof(*tab));Entry*e=calloc(blocks,sizeof(*e));unsigned char*c=malloc(buffer_size),*t=malloc(buffer_size),*p=malloc(buffer_size),*first=malloc(buffer_size);
if(!tab||!e||!c||!t||!p||!first)goto fail;
size_t ec=0,plen=0,flen=0;uint64_t off=0,end=0;if(!mode)puts("Duplicate blocks:");
for(size_t i=0;i<blocks;i++){size_t n=(size-off)<bs?(size_t)(size-off):bs;if(fread(c,1,n,in)!=n)goto fail;
if(!i){memcpy(first,c,n);flen=n;}if(i&&(plen!=n||memcmp(p,c,n)))r->boundary++;
uint64_t h=hash_data(c,n);size_t s=slot(h,cap-1),found=SIZE_MAX;
for(size_t q=tab[s];q;q=e[q-1].next){Entry*x=&e[q-1];if(x->hash==h&&x->len==n&&equal_spool(sp,x->pos,c,n,t)){found=q-1;break;}}
if(found!=SIZE_MAX){Entry*x=&e[found];if(x->count==1){r->groups++;if(!mode)printf("  Group %zu: original block %zu\n",r->groups,x->first);}
if(fprintf(dp,"%zu,%zu,%" PRIu64 ",%" PRIu64 ",%zu\n",x->first,i,(uint64_t)x->first*bs,off,n)<0)goto fail;
if(!mode)printf("    duplicate block %zu\n",i);x->count++;r->duplicate++;r->redundant+=n;
}else{if(end>(uint64_t)LONG_MAX||fseek(sp,(long)end,SEEK_SET)||fwrite(c,1,n,sp)!=n)goto fail;
e[ec]=(Entry){h,end,i,n,1,tab[s]};tab[s]=++ec;end+=n;}
memcpy(p,c,n);plen=n;off+=n;}
if(wrap&&blocks>1&&(plen!=flen||memcmp(p,first,flen)))r->boundary++;
r->total=blocks;r->unique=ec;free(tab);free(e);free(c);free(t);free(p);free(first);return 1;
fail:fputs("blockscope: analysis failed (I/O or memory error)\n",stderr);free(tab);free(e);free(c);free(t);free(p);free(first);return 0;}
static void jsonout(const char*path,uint64_t size,size_t bs,int wrap,const Report*r,FILE*d){
printf("{\n \"version\":\"%s\",\n \"file\":",VERSION);js(path);
printf(",\n \"file_size_bytes\":%" PRIu64 ",\n \"block_size_bytes\":%zu,\n \"wrap_enabled\":%s,\n \"total_blocks\":%zu,\n \"unique_blocks\":%zu,\n \"duplicate_blocks\":%zu,\n \"duplicate_groups\":%zu,\n \"redundant_bytes\":%" PRIu64 ",\n \"estimated_unique_bytes\":%" PRIu64 ",\n \"potential_savings_percent\":%.2f,\n \"boundary_changes\":%zu,\n \"duplicates\":[",size,bs,wrap?"true":"false",r->total,r->unique,r->duplicate,r->groups,r->redundant,size-r->redundant,100.0*(double)r->redundant/(double)size,r->boundary);
rewind(d);char line[256];size_t k=0;while(fgets(line,sizeof line,d)){size_t a,b,n;uint64_t x,y;if(sscanf(line,"%zu,%zu,%" SCNu64 ",%" SCNu64 ",%zu",&a,&b,&x,&y,&n)==5)printf("%s\n  {\"original_block\":%zu,\"duplicate_block\":%zu,\"original_offset\":%" PRIu64 ",\"duplicate_offset\":%" PRIu64 ",\"length_bytes\":%zu}",k++?",":"",a,b,x,y,n);}puts(k?"\n ]\n}":" ]\n}");}
static void csvout(const char*path,uint64_t size,const Report*r,FILE*d){puts("record_type,file,original_block,duplicate_block,original_offset,duplicate_offset,length_bytes,metric,value");rewind(d);char line[256];while(fgets(line,sizeof line,d)){size_t a,b,n;uint64_t x,y;if(sscanf(line,"%zu,%zu,%" SCNu64 ",%" SCNu64 ",%zu",&a,&b,&x,&y,&n)==5){fputs("duplicate,",stdout);csvs(path);printf(",%zu,%zu,%" PRIu64 ",%" PRIu64 ",%zu,,\n",a,b,x,y,n);}}
const char*names[]={"total_blocks","unique_blocks","duplicate_blocks","duplicate_groups","redundant_bytes","boundary_changes","potential_savings_percent"};char v[7][64];snprintf(v[0],64,"%zu",r->total);snprintf(v[1],64,"%zu",r->unique);snprintf(v[2],64,"%zu",r->duplicate);snprintf(v[3],64,"%zu",r->groups);snprintf(v[4],64,"%" PRIu64,r->redundant);snprintf(v[5],64,"%zu",r->boundary);snprintf(v[6],64,"%.2f",100.0*(double)r->redundant/(double)size);for(size_t i=0;i<7;i++){fputs("summary,",stdout);csvs(path);printf(",,,,,,%s,%s\n",names[i],v[i]);}}
static void usage(const char*p){fprintf(stderr,"BlockScope %s - streaming binary redundancy analyzer\nUsage: %s <file> <block-size> [--wrap] [--json | --csv]\nOptions: --wrap, --json, --csv, -h/--help, -v/--version\n",VERSION,p);}
int main(int argc,char**argv){if(argc==2&&(!strcmp(argv[1],"--help")||!strcmp(argv[1],"-h"))){usage(argv[0]);return 0;}if(argc==2&&(!strcmp(argv[1],"--version")||!strcmp(argv[1],"-v"))){puts("BlockScope " VERSION);return 0;}if(argc<3||argc>5){usage(argv[0]);return 1;}
errno=0;char*end=NULL;unsigned long long v=strtoull(argv[2],&end,10);if(errno||!argv[2][0]||argv[2][0]=='-'||*end||!v||v>(unsigned long long)SIZE_MAX){fputs("blockscope: invalid block size\n",stderr);return 1;}
int wrap=0,mode=0;for(int i=3;i<argc;i++){if(!strcmp(argv[i],"--wrap")&&!wrap)wrap=1;else if(!strcmp(argv[i],"--json")&&!mode)mode=1;else if(!strcmp(argv[i],"--csv")&&!mode)mode=2;else{fprintf(stderr,"blockscope: invalid/conflicting option %s\n",argv[i]);return 1;}}
FILE*in=fopen(argv[1],"rb");if(!in){fprintf(stderr,"blockscope: %s\n",strerror(errno));return 1;}if(fseek(in,0,SEEK_END)){fclose(in);return 1;}long z=ftell(in);if(z<=0||fseek(in,0,SEEK_SET)){fputs("blockscope: empty file or size error\n",stderr);fclose(in);return 1;}
FILE*sp=tmpfile(),*dp=tmpfile();if(!sp||!dp){fputs("blockscope: temporary storage unavailable\n",stderr);if(sp)fclose(sp);if(dp)fclose(dp);fclose(in);return 1;}
uint64_t size=(uint64_t)z;Report r;int ok=analyze(in,size,(size_t)v,wrap,mode,&r,sp,dp);fclose(in);if(ok){if(mode==1)jsonout(argv[1],size,(size_t)v,wrap,&r,dp);else if(mode==2)csvout(argv[1],size,&r,dp);else{printf("BlockScope %s\nFile size: %" PRIu64 "\nBlock size: %zu\nBlocks: %zu\nUnique: %zu\nDuplicates: %zu\nDuplicate groups: %zu\nRedundant bytes: %" PRIu64 "\nPotential savings: %.2f%%\nBoundary changes: %zu\nWrap: %s\n",VERSION,size,(size_t)v,r.total,r.unique,r.duplicate,r.groups,r.redundant,100.0*(double)r.redundant/(double)size,r.boundary,wrap?"on":"off");}}
fclose(sp);fclose(dp);return ok?0:1;}
