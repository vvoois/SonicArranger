#include "SonicPlayback.h"
#include <string.h>
int main(void){
 if(sap_api_version()!=0x00010002u)return 1;
 if(sap_open_memory(NULL,0)!=NULL)return 2;
 if(strlen(sap_last_error())==0)return 3;
 if(sap_set_stereo_mix(NULL,SAP_LRRL,80)!=SAP_ERROR)return 4;
 sap_close(NULL);
 return 0;
}
