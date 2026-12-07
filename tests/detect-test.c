#include <stdio.h>
#include "../src/iso-detect.h"
static int rd(void *c, uint64_t off, void *b, uint32_t n){ FILE*f=c; if(fseeko(f,(off_t)off,SEEK_SET))return 0; return fread(b,1,n,f)==n; }
int main(int argc,char**argv){
  static const char*os[]={"Windows 7","Windows 10","Ubuntu","Other Linux","Other"};
  static const char*ar[]={"x64","x86","ARM","unknown"};
  for(int i=1;i<argc;i++){FILE*f=fopen(argv[i],"rb");IsoInfo info;int ok=f&&iso_detect(rd,f,&info);if(f)fclose(f);
    if(!ok){printf("%s: unreadable\n",argv[i]);continue;}
    printf("%s: os=%s arch=%s fw=%s label=[%s] bios=%d efi=%d udf=%d\n   %s\n",argv[i],info.os>=0?os[info.os]:"unknown",ar[info.arch],info.uefi?"UEFI":"BIOS",info.label,info.bootBios,info.bootEfi,info.udf,info.evidence);}
}
