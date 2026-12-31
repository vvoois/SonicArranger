/* Portable example: render subsong 0 to a new PCM16 stereo RIFF/WAV file. */
#include "SonicPlayback.h"
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
static int u32(FILE* f,uint32_t x){unsigned char b[4]={(unsigned char)x,(unsigned char)(x>>8),(unsigned char)(x>>16),(unsigned char)(x>>24)};return fwrite(b,1,4,f)==4;}
static int u16(FILE* f,uint16_t x){unsigned char b[2]={(unsigned char)x,(unsigned char)(x>>8)};return fwrite(b,1,2,f)==2;}
static int tag(FILE* f,const char* s){return fwrite(s,1,4,f)==4;}
int main(int argc,char** argv){
    if(argc!=3){fprintf(stderr,"SapRender <module.sa> <new-output.wav>\n");return 1;}
    sap_player* p=sap_open_file(argv[1]);
    if(!p){fprintf(stderr,"%s\n",sap_last_error());return 1;}
    if(sap_start(p,0,48000,2,SAP_PAL|SAP_FILTER)!=SAP_OK){fprintf(stderr,"%s\n",sap_last_error());sap_close(p);return 1;}
    FILE* f=fopen(argv[2],"wbx");
    if(!f){fprintf(stderr,"Cannot create output (file must not exist).\n");sap_close(p);return 1;}
    int ok=tag(f,"RIFF")&&u32(f,0)&&tag(f,"WAVE")&&tag(f,"fmt ")&&u32(f,16)&&u16(f,1)&&u16(f,2)&&u32(f,48000)&&u32(f,192000)&&u16(f,4)&&u16(f,16)&&tag(f,"data")&&u32(f,0);
    uint32_t total=0;int16_t pcm[4096*2];unsigned char bytes[4096*4];
    while(ok){int32_t n=sap_render(p,pcm,4096);if(n<0){fprintf(stderr,"%s\n",sap_last_error());ok=0;break;}if(!n)break;
        uint32_t count=(uint32_t)n*4;if(count>UINT32_MAX-36-total){ok=0;break;}
        for(int i=0;i<n*2;++i){uint16_t v=(uint16_t)pcm[i];bytes[2*i]=(unsigned char)v;bytes[2*i+1]=(unsigned char)(v>>8);}
        ok=fwrite(bytes,1,count,f)==count;total+=count;
    }
    if(ok)ok=fseek(f,4,SEEK_SET)==0&&u32(f,total+36)&&fseek(f,40,SEEK_SET)==0&&u32(f,total);
    if(fclose(f)!=0)ok=0;sap_close(p);
    if(!ok){remove(argv[2]);fprintf(stderr,"Render failed.\n");return 1;}
    printf("Rendered %u frames at 48000 Hz.\n",total/4);return 0;
}
