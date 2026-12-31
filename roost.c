/* Roost 1.0.1
   Designed by Luminia. Built by AlaPenna, an AI agent (Muse).
   MIT licensed; see LICENSE. CrystalDiskInfo is separately MIT licensed
   by hiyohiyo; see License/COPYRIGHT.txt in the release zip.

   Runs CrystalDiskInfo (DiskInfo64.exe /CopyExit) hidden, reads DiskInfo.txt,
   and shows each drive in its own labelled read-only box in a proper Win32
   dialogue, so the readings can be read with a screen reader.
   Serial numbers are never shown; they are redacted from the saved report,
   along with the raw hex dump sections that encode them.
   Fields a drive does not report are omitted, never guessed. */
#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#ifdef _WIN32
#include <windows.h>
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include <stdint.h>
#include <stdarg.h>

#define MAX_DRIVES 8

/* ---------- portable parser (also compiled into the offline test) ---------- */

typedef struct {
    char model[256];
    char letter[64];
    char health[128];
    char temp[128];
    char hours[128];
    char pcount[128];
    char size[128];
    char interface_[128];
    char standard[128];
    char transfer[128];
    char firmware[128];
    char host_reads[128];
    char host_writes[128];
    long long unsafe_shutdowns; int has_unsafe;
    long long media_errors;     int has_media;
    long long critical_warning; int has_critical;
    long long percentage_used;  int has_pct;
    long long available_spare;  int has_spare;
    long long error_log_entries;int has_errlog;
    long long reallocated;      int has_realloc;
    long long pending;          int has_pending;
    long long uncorrectable;    int has_uncorr;
} DriveInfo;

/* value after first colon on a line containing key */
static int get_value(const char *block,const char *key,char *out,size_t n){
    const char *p=block;
    while(p && *p){
        const char *e=strchr(p,'\n'); size_t len=e?(size_t)(e-p):strlen(p);
        char line[1024]; if(len>=sizeof(line)) len=sizeof(line)-1;
        memcpy(line,p,len); line[len]=0;
        char *k=strstr(line,key);
        if(k){ char *c=strchr(k,':'); if(c){ c++; while(*c==' '||*c=='\t')c++;
            strncpy(out,c,n-1); out[n-1]=0;
            char *r=strpbrk(out,"\r\n"); if(r)*r=0;
            /* "Drive Letter : C: -- S.M.A.R.T. ----" on one line */
            char *dash=strstr(out," -- "); if(dash)*dash=0;
            /* trim trailing spaces */
            size_t L=strlen(out); while(L>0 && (out[L-1]==' '||out[L-1]=='\t')) out[--L]=0;
            return 1; } }
        p=e?e+1:NULL;
    }
    return 0;
}
/* S.M.A.R.T. attribute line, two real CrystalDiskInfo shapes:
     NVMe: "0D 0000000000A9 Unsafe Shutdowns"        (ID, hex raw, name)
     SATA: "05 100 100 _50 000000000003 Reallocated Sectors Count"
           (ID, Cur, Wor, Thr, hex raw, name)
   The name must match the end of the line exactly, so "Available Spare"
   does not match "Available Spare Threshold". The raw value is the
   12-hex-digit token immediately before the name in both shapes. */
static int get_attr(const char *block,const char *name,long long *val){
    size_t nlen=strlen(name);
    const char *p=block;
    while(p && *p){
        const char *e=strchr(p,'\n'); size_t len=e?(size_t)(e-p):strlen(p);
        char line[1024]; if(len>=sizeof(line)) len=sizeof(line)-1;
        memcpy(line,p,len); line[len]=0;
        size_t L=strlen(line);
        while(L>0 && (line[L-1]=='\r'||line[L-1]==' '||line[L-1]=='\t')) line[--L]=0;
        if(L>nlen && strcmp(line+L-nlen,name)==0 && line[L-nlen-1]==' '){
            /* token before the name */
            char *end=line+L-nlen-1;
            while(end>line && end[-1]==' ') end--;
            char *start=end;
            while(start>line && start[-1]!=' ' && start[-1]!='\t') start--;
            char raw[32]; size_t rl=(size_t)(end-start);
            if(rl>0 && rl<sizeof(raw)){
                memcpy(raw,start,rl); raw[rl]=0;
                char *ep=NULL; long long v=strtoll(raw,&ep,16);
                if(ep && *ep==0){ *val=v; return 1; }
            }
        }
        p=e?e+1:NULL;
    }
    return 0;
}
static int get_attr_any(const char *block,const char *const *names,int n,long long *val){
    for(int i=0;i<n;i++) if(get_attr(block,names[i],val)) return 1;
    return 0;
}
/* header value, ignoring CrystalDiskInfo's "----" not-reported marker */
static void get_field(const char *block,const char *key,char *out,size_t n){
    out[0]=0;
    if(get_value(block,key,out,n) && strncmp(out,"----",4)==0) out[0]=0;
}

/* Parse real drive blocks only: a block starts at a "Model :" line and must
   contain "Health Status". The Disk List / Controller Map sections name the
   models but have no "Model :" line, so they cannot create duplicates. */
static int parse_diskinfo(const char *full,DriveInfo *drives,int max_drives){
    int count=0;
    const char *p=full;
    while(count<max_drives){
        const char *m=strstr(p,"Model :");
        if(!m) break;
        const char *next=strstr(m+7,"Model :");
        size_t blen=next?(size_t)(next-m):strlen(m);
        char *block=(char*)malloc(blen+1);
        if(!block) break;
        memcpy(block,m,blen); block[blen]=0;
        if(strstr(block,"Health Status")){
            DriveInfo *d=&drives[count];
            memset(d,0,sizeof(*d));
            strcpy(d->model,"Unknown model");
            get_value(block,"Model",d->model,sizeof(d->model));
            get_field(block,"Drive Letter",d->letter,sizeof(d->letter));
            get_field(block,"Health Status",d->health,sizeof(d->health));
            get_field(block,"Temperature",d->temp,sizeof(d->temp));
            get_field(block,"Power On Hours",d->hours,sizeof(d->hours));
            get_field(block,"Power On Count",d->pcount,sizeof(d->pcount));
            get_field(block,"Disk Size",d->size,sizeof(d->size));
            { char *paren=strchr(d->size,'('); /* "120.0 GB (8.4/...)" */
              if(paren){ *paren=0; size_t L=strlen(d->size);
                  while(L>0&&d->size[L-1]==' ') d->size[--L]=0; } }
            get_field(block,"Interface",d->interface_,sizeof(d->interface_));
            get_field(block,"Standard",d->standard,sizeof(d->standard));
            get_field(block,"Transfer Mode",d->transfer,sizeof(d->transfer));
            get_field(block,"Firmware",d->firmware,sizeof(d->firmware));
            get_field(block,"Host Reads",d->host_reads,sizeof(d->host_reads));
            if(!d->host_reads[0]) get_field(block,"Total Host Reads",d->host_reads,sizeof(d->host_reads));
            get_field(block,"Host Writes",d->host_writes,sizeof(d->host_writes));
            if(!d->host_writes[0]) get_field(block,"Total Host Writes",d->host_writes,sizeof(d->host_writes));
            { static const char *const unsafe_names[]={
                  "Unsafe Shutdowns","Unsafe Shutdown Count","Unsafe Shutdowns Count"};
              d->has_unsafe=get_attr_any(block,unsafe_names,3,&d->unsafe_shutdowns); }
            d->has_media   =get_attr(block,"Media and Data Integrity Errors",&d->media_errors);
            d->has_critical=get_attr(block,"Critical Warning",&d->critical_warning);
            d->has_pct     =get_attr(block,"Percentage Used",&d->percentage_used);
            d->has_spare   =get_attr(block,"Available Spare",&d->available_spare);
            d->has_errlog  =get_attr(block,"Number of Error Information Log Entries",&d->error_log_entries);
            { static const char *const realloc_names[]={
                  "Reallocated Sectors Count","Reallocated Sector Count"};
              d->has_realloc=get_attr_any(block,realloc_names,2,&d->reallocated); }
            d->has_pending =get_attr(block,"Current Pending Sector Count",&d->pending);
            { static const char *const uncorr_names[]={
                  "Uncorrectable Sector Count",
                  "Offline Uncorrectable Sector Count",
                  "Smart Off-line Scan Uncorrectable Error Count"};
              d->has_uncorr=get_attr_any(block,uncorr_names,3,&d->uncorrectable); }
            count++;
        }
        free(block);
        if(!next) break;
        p=next;
    }
    return count;
}




/* Plain verdict from CrystalDiskInfo's health status only. Returns NULL
   for a status we do not recognise, so no verdict is invented. */
static const char *verdict_for(const char *health){
    if(!health || !health[0]) return NULL;
    if(strncmp(health,"Good",4)==0)    return "Verdict: Good. No action needed.";
    if(strncmp(health,"Caution",7)==0) return "Verdict: Caution. Back up soon and watch this drive.";
    if(strncmp(health,"Bad",3)==0)     return "Verdict: Bad. Back up now.";
    if(strncmp(health,"Unknown",7)==0) return "Verdict: Unknown. Health could not be determined.";
    return NULL;
}


/* Build one drive's summary text exactly as shown in its box (and exactly
   what its Copy summary button copies). Verdict first, serial-free, CRLF
   line endings. Portable so the offline test prints the copied text. */
static void append_line(char *out,size_t n,const char *fmt,...){
    size_t used=strlen(out);
    if(used+1>=n) return;
    va_list ap; va_start(ap,fmt);
    vsnprintf(out+used,n-used,fmt,ap);
    va_end(ap);
}
static void build_drive_summary(const DriveInfo *d,char *out,size_t n){
    out[0]=0;
    const char *verdict=verdict_for(d->health);
    if(verdict) append_line(out,n,"%s\r\n",verdict);
    append_line(out,n,"Model: %s\r\n",d->model);
    if(d->letter[0]) append_line(out,n,"Drive letter: %s\r\n",d->letter);
    if(d->health[0]) append_line(out,n,"Health: %s\r\n",d->health);
    if(d->temp[0]) append_line(out,n,"Temperature: %s\r\n",d->temp);
    if(d->size[0]) append_line(out,n,"Capacity: %s\r\n",d->size);
    if(d->interface_[0]) append_line(out,n,"Interface: %s\r\n",d->interface_);
    if(d->standard[0]) append_line(out,n,"Standard: %s\r\n",d->standard);
    if(d->transfer[0]) append_line(out,n,"Transfer mode: %s\r\n",d->transfer);
    if(d->firmware[0]) append_line(out,n,"Firmware: %s\r\n",d->firmware);
    if(d->has_realloc) append_line(out,n,"Reallocated sectors: %lld\r\n",d->reallocated);
    if(d->has_pending) append_line(out,n,"Current pending sectors: %lld\r\n",d->pending);
    if(d->has_uncorr) append_line(out,n,"Uncorrectable sectors: %lld\r\n",d->uncorrectable);
    if(d->has_unsafe) append_line(out,n,"Unsafe shutdowns: %lld\r\n",d->unsafe_shutdowns);
    if(d->has_media) append_line(out,n,"Media and data integrity errors: %lld\r\n",d->media_errors);
    if(d->has_critical) append_line(out,n,"Critical warning: %lld\r\n",d->critical_warning);
    if(d->has_pct) append_line(out,n,"Percentage used: %lld percent\r\n",d->percentage_used);
    if(d->has_spare) append_line(out,n,"Available spare: %lld percent\r\n",d->available_spare);
    if(d->has_errlog) append_line(out,n,"Error log entries: %lld\r\n",d->error_log_entries);
    if(d->host_reads[0]) append_line(out,n,"Total host reads: %s\r\n",d->host_reads);
    if(d->host_writes[0]) append_line(out,n,"Total host writes: %s\r\n",d->host_writes);
    if(d->hours[0]) append_line(out,n,"Power on hours: %s\r\n",d->hours);
    if(d->pcount[0]) append_line(out,n,"Power on count: %s\r\n",d->pcount);
}

/* Copy button wording. Drive letter when there is one (letters are unique
   even when two drives share a model); otherwise drive number and model,
   so the button is never ambiguous. */
static void copy_button_label(const DriveInfo *d,int index,char *out,size_t n){
    if(d->letter[0])
        snprintf(out,n,"Copy summary for %s",d->letter);
    else
        snprintf(out,n,"Copy summary for drive %d, %s",index+1,d->model);
}

/* Redact serial numbers and drop raw hex dump sections (they encode the
   serial). Portable char version; the Windows code converts to/from wide.
   Hex sections are the "-- NAME_WITH_UNDERSCORES ----" headings other than
   the S.M.A.R.T. attribute table, e.g. IDENTIFY_DEVICE, SMART_READ_DATA,
   SMART_READ_THRESHOLD, SMART_NVME, ATA_PASS_THROUGH. */
static char *redact_text(const char *in){
    size_t cap=strlen(in)+1024;
    char *out=(char*)malloc(cap);
    if(!out) return NULL;
    out[0]=0; size_t used=0;
    int skipping=0;
    const char *p=in;
    while(p && *p){
        const char *e=strchr(p,'\n');
        size_t len=e?(size_t)(e-p+1):strlen(p);
        char line[2048];
        size_t clen=len<2047?len:2047;
        memcpy(line,p,clen); line[clen]=0;
        const char *t=line; while(*t==' '||*t=='\t') t++;
        int is_heading=(strncmp(t,"-- ",3)==0);
        int is_hex_heading=is_heading && strchr(t,'_')!=NULL &&
                           strstr(t,"S.M.A.R.T.")==NULL;
        const char *emit=NULL; char emit_buf[2100];
        if(is_hex_heading){
            if(!skipping) emit="[raw hex dump removed: it encodes the serial number]\r\n";
            skipping=1;
        }else if(skipping){
            if(is_heading || (t[0]=='(' && t[1]>='0' && t[1]<='9')){
                skipping=0; emit=line;
            }
        }else if(strstr(line,"Serial Number")){
            char *c=strchr(line,':');
            if(c){ size_t pre=(size_t)(c-line)+1;
                snprintf(emit_buf,sizeof(emit_buf),"%.*s [redacted]\r\n",(int)pre,line);
            }else snprintf(emit_buf,sizeof(emit_buf),"Serial Number : [redacted]\r\n");
            emit=emit_buf;
        }else emit=line;
        if(emit){
            size_t el=strlen(emit);
            if(used+el+1>cap){ cap=(used+el+1)*2; out=(char*)realloc(out,cap); if(!out) return NULL; }
            memcpy(out+used,emit,el+1); used+=el;
        }
        p=e?e+1:NULL;
    }
    return out;
}

#ifdef ROOST_PARSER_TEST
int main(int argc,char **argv){
    if(argc<2){ fprintf(stderr,"usage: parser_test FILE [--redact]\n"); return 2; }
    FILE *f=fopen(argv[1],"rb");
    if(!f){ perror("fopen"); return 2; }
    fseek(f,0,SEEK_END); long n=ftell(f); fseek(f,0,SEEK_SET);
    char *buf=(char*)malloc((size_t)n+1);
    if(fread(buf,1,(size_t)n,f)!=(size_t)n){ fprintf(stderr,"read fail\n"); return 2; }
    buf[n]=0; fclose(f);
    if(argc>2 && strcmp(argv[2],"--redact")==0){
        char *r=redact_text(buf); fputs(r?r:"(redact failed)",stdout); return 0;
    }
    DriveInfo drives[MAX_DRIVES];
    int count=parse_diskinfo(buf,drives,MAX_DRIVES);
    printf("drives=%d\n",count);
    for(int i=0;i<count;i++){
        DriveInfo *d=&drives[i];
        printf("drive %d: verdict=[%s] model=[%s] letter=[%s] health=[%s] temp=[%s] size=[%s] "
               "interface=[%s] standard=[%s] transfer=[%s] firmware=[%s] reads=[%s] writes=[%s] "
               "unsafe=%lld media=%lld critical=%lld pct=%lld spare=%lld errlog=%lld "
               "realloc=%lld pending=%lld uncorr=%lld hours=[%s] count=[%s]\n",
               i+1,verdict_for(d->health)?verdict_for(d->health):"(none)",d->model,d->letter,d->health,d->temp,d->size,
               d->interface_,d->standard,d->transfer,d->firmware,d->host_reads,d->host_writes,
               d->has_unsafe?d->unsafe_shutdowns:-1,
               d->has_media?d->media_errors:-1,
               d->has_critical?d->critical_warning:-1,
               d->has_pct?d->percentage_used:-1,
               d->has_spare?d->available_spare:-1,
               d->has_errlog?d->error_log_entries:-1,
               d->has_realloc?d->reallocated:-1,
               d->has_pending?d->pending:-1,
               d->has_uncorr?d->uncorrectable:-1,
               d->hours,d->pcount);
        char clabel[512]; copy_button_label(d,i,clabel,sizeof(clabel));
        char summary[8192]; build_drive_summary(d,summary,sizeof(summary));
        printf("copy button %d: [%s]\ncopy text %d:\n%s--- end copy text %d ---\n",
               i+1,clabel,i+1,summary,i+1);
    }
    free(buf);
    return 0;
}
#endif /* ROOST_PARSER_TEST */

#ifdef _WIN32
/* ---------- Windows wrapper ---------- */

#define ID_EDIT_BASE 1100
#define ID_COPY_BASE 1200
#define ID_STATUS 1003
#define ID_OPEN_REPORT 1002
#define CDI_TIMEOUT_MS 90000

static wchar_t g_dir[MAX_PATH];
static wchar_t g_report[MAX_PATH];
static wchar_t g_labels[MAX_DRIVES][512];
static wchar_t g_bodies[MAX_DRIVES][8192];
static wchar_t g_copy_labels[MAX_DRIVES][512];
static int g_drive_count = 0;
static wchar_t g_all_summary[65536];

static void to_wide(const char *s, wchar_t *out, size_t n){
    if(!s){ out[0]=0; return; }
    MultiByteToWideChar(CP_UTF8,0,s,-1,out,(int)n);
    out[n-1]=0;
}
static void cat_w(wchar_t *dst,size_t n,const wchar_t *s){
    size_t used=wcslen(dst);
    if(used+1<n) wcsncat(dst,s,n-used-1);
}
static void cat_a(wchar_t *dst,size_t n,const char *s){
    wchar_t b[4096]; to_wide(s,b,4096); cat_w(dst,n,b);
}

static void add_container(const wchar_t *label,const wchar_t *body,const wchar_t *copy_label){
    if(g_drive_count>=MAX_DRIVES) return;
    wcsncpy(g_labels[g_drive_count],label,511); g_labels[g_drive_count][511]=0;
    wcsncpy(g_bodies[g_drive_count],body,8191); g_bodies[g_drive_count][8191]=0;
    wcsncpy(g_copy_labels[g_drive_count],copy_label,511); g_copy_labels[g_drive_count][511]=0;
    g_drive_count++;
}

/* One labelled error container; the reason is announced in the dialogue,
   not just written to the report. */
static void add_error(const wchar_t *label,const wchar_t *body){
    add_container(label,body,L"Copy error summary");
    cat_w(g_all_summary,65536,label); cat_w(g_all_summary,65536,L"\r\n");
    cat_w(g_all_summary,65536,body); cat_w(g_all_summary,65536,L"\r\n");
}

/* Read a whole file and decode to wide text. Handles UTF-16LE/BE with or
   without BOM (NUL-pattern sniff), UTF-8 with or without BOM, and ANSI. */
static wchar_t *read_text_file(const wchar_t *path,DWORD *err){
    *err=0;
    HANDLE h=CreateFileW(path,GENERIC_READ,FILE_SHARE_READ,NULL,OPEN_EXISTING,0,NULL);
    if(h==INVALID_HANDLE_VALUE){ *err=GetLastError(); return NULL; }
    LARGE_INTEGER sz;
    if(!GetFileSizeEx(h,&sz)||sz.QuadPart<=0||sz.QuadPart>64*1024*1024){
        CloseHandle(h); *err=ERROR_INVALID_DATA; return NULL;
    }
    size_t n=(size_t)sz.QuadPart;
    unsigned char *buf=(unsigned char*)malloc(n+2);
    DWORD got=0;
    BOOL ok=ReadFile(h,buf,(DWORD)n,&got,NULL);
    CloseHandle(h);
    if(!ok||got!=n){ free(buf); *err=ERROR_READ_FAULT; return NULL; }
    buf[n]=0; buf[n+1]=0;

    wchar_t *out=NULL;
    int is16le=0,is16be=0;
    if(n>=2&&buf[0]==0xFF&&buf[1]==0xFE) is16le=1;
    else if(n>=2&&buf[0]==0xFE&&buf[1]==0xFF) is16be=1;
    else if(n>=4){
        /* sniff: ASCII text in UTF-16 has NULs on one side */
        int le=0,be=0;
        for(size_t i=0;i+1<n&&i<200;i+=2){
            if(buf[i]!=0&&buf[i+1]==0) le++;
            if(buf[i]==0&&buf[i+1]!=0) be++;
        }
        if(le>10&&be==0) is16le=1;
        else if(be>10&&le==0) is16be=1;
    }
    if(is16le||is16be){
        size_t start=(n>=2&&((buf[0]==0xFF&&buf[1]==0xFE)||(buf[0]==0xFE&&buf[1]==0xFF)))?2:0;
        size_t chars=(n-start)/2;
        out=(wchar_t*)malloc((chars+1)*sizeof(wchar_t));
        for(size_t i=0;i<chars;i++){
            unsigned char a=buf[start+2*i],b=buf[start+2*i+1];
            out[i]=(wchar_t)(is16le?(a|(b<<8)):(b|(a<<8)));
        }
        out[chars]=0;
    }else{
        size_t start=(n>=3&&buf[0]==0xEF&&buf[1]==0xBB&&buf[2]==0xBF)?3:0;
        int need=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,(char*)buf+start,
                                     (int)(n-start),NULL,0);
        UINT cp=CP_UTF8;
        if(need<=0){ cp=CP_ACP;
            need=MultiByteToWideChar(cp,0,(char*)buf+start,(int)(n-start),NULL,0); }
        if(need<=0){ free(buf); *err=ERROR_INVALID_DATA; return NULL; }
        out=(wchar_t*)malloc(((size_t)need+1)*sizeof(wchar_t));
        MultiByteToWideChar(cp,0,(char*)buf+start,(int)(n-start),out,need);
        out[need]=0;
    }
    free(buf);
    return out;
}

static char *wide_to_utf8(const wchar_t *w){
    int need=WideCharToMultiByte(CP_UTF8,0,w,-1,NULL,0,NULL,NULL);
    if(need<=0) return NULL;
    char *out=(char*)malloc((size_t)need);
    WideCharToMultiByte(CP_UTF8,0,w,-1,out,need,NULL,NULL);
    return out;
}

/* Wide wrapper around the portable redact_text. */
static wchar_t *redact(const wchar_t *in){
    char *utf8=wide_to_utf8(in);
    if(!utf8) return NULL;
    char *r=redact_text(utf8);
    free(utf8);
    if(!r) return NULL;
    size_t cap=strlen(r)+1;
    wchar_t *out=(wchar_t*)malloc(cap*sizeof(wchar_t));
    if(out) to_wide(r,out,cap);
    free(r);
    return out;
}

static void save_report(const wchar_t *full_redacted){
    wsprintfW(g_report,L"%s\\Roost Report.txt",g_dir);
    HANDLE h=CreateFileW(g_report,GENERIC_WRITE,0,NULL,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,NULL);
    if(h==INVALID_HANDLE_VALUE) return;
    DWORD w=0; unsigned char bom[2]={0xFF,0xFE}; WriteFile(h,bom,2,&w,NULL);
    WriteFile(h,g_all_summary,(DWORD)(wcslen(g_all_summary)*sizeof(wchar_t)),&w,NULL);
    if(full_redacted){
        const wchar_t *sep=L"\r\n----- Full CrystalDiskInfo output (serial numbers redacted) -----\r\n\r\n";
        WriteFile(h,sep,(DWORD)(wcslen(sep)*sizeof(wchar_t)),&w,NULL);
        WriteFile(h,full_redacted,(DWORD)(wcslen(full_redacted)*sizeof(wchar_t)),&w,NULL);
    }
    CloseHandle(h);
}

/* Run CrystalDiskInfo hidden, read fresh DiskInfo.txt, build containers.
   Every failure gets its own labelled error container, with the reason
   stated in the dialogue. */
static void collect(void){
    g_drive_count=0; g_all_summary[0]=0;
    cat_w(g_all_summary,65536,L"Roost 1.0.1 summary\r\n\r\n");

    wchar_t exe[MAX_PATH],txt[MAX_PATH];
    wsprintfW(exe,L"%s\\DiskInfo64.exe",g_dir);
    wsprintfW(txt,L"%s\\DiskInfo.txt",g_dir);

    if(GetFileAttributesW(exe)==INVALID_FILE_ATTRIBUTES){
        add_error(L"Roost error: CrystalDiskInfo not found",
            L"DiskInfo64.exe was not found beside Roost.exe, so no drive "
            L"information could be read.\r\n\r\nExtract the whole Roost zip "
            L"into one folder and keep all the files together, then run Roost "
            L"again.\r\n");
        save_report(NULL);
        return;
    }

    /* Delete any old DiskInfo.txt first so a stale file is never shown as
       fresh. If it cannot be deleted, remember its timestamp and check. */
    FILETIME before={0,0}; int had_before=0;
    {
        WIN32_FILE_ATTRIBUTE_DATA fad;
        if(GetFileAttributesExW(txt,GetFileExInfoStandard,&fad)){
            before=fad.ftLastWriteTime; had_before=1;
        }
        if(had_before) DeleteFileW(txt);
        if(GetFileAttributesW(txt)!=INVALID_FILE_ATTRIBUTES){
            /* still there: deletion failed, timestamp check will decide */
        }else{
            had_before=0;
        }
    }

    STARTUPINFOW si; ZeroMemory(&si,sizeof(si)); si.cb=sizeof(si);
    si.dwFlags=STARTF_USESHOWWINDOW; si.wShowWindow=SW_HIDE;
    PROCESS_INFORMATION pi; ZeroMemory(&pi,sizeof(pi));
    wchar_t cmd[MAX_PATH+64];
    wsprintfW(cmd,L"\"%s\" /CopyExit",exe);
    if(!CreateProcessW(NULL,cmd,NULL,NULL,FALSE,CREATE_NO_WINDOW,NULL,g_dir,&si,&pi)){
        DWORD err=GetLastError();
        wchar_t body[1024];
        wsprintfW(body,L"Windows could not start CrystalDiskInfo (DiskInfo64.exe). "
                       L"Error code %lu.\r\n\r\nA report was saved as Roost "
                       L"Report.txt in this folder. Keep that file if you ask for "
                       L"help with this problem.\r\n",(unsigned long)err);
        add_error(L"Roost error: CrystalDiskInfo would not start",body);
        save_report(NULL);
        return;
    }
    DWORD wait=WaitForSingleObject(pi.hProcess,CDI_TIMEOUT_MS);
    if(wait==WAIT_TIMEOUT){
        TerminateProcess(pi.hProcess,124);
        WaitForSingleObject(pi.hProcess,5000);
        CloseHandle(pi.hProcess); CloseHandle(pi.hThread);
        add_error(L"Roost error: CrystalDiskInfo timed out",
            L"CrystalDiskInfo did not finish within 90 seconds, so it was stopped "
            L"and no drive information was read. This can happen if a drive is "
            L"disconnecting.\r\n\r\nTry Roost once more. If it times out "
            L"again, keep Roost Report.txt from this folder if you ask "
            L"for help.\r\n");
        save_report(NULL);
        return;
    }
    DWORD code=0;
    GetExitCodeProcess(pi.hProcess,&code);
    CloseHandle(pi.hProcess); CloseHandle(pi.hThread);

    if(GetFileAttributesW(txt)==INVALID_FILE_ATTRIBUTES){
        wchar_t body[1024];
        wsprintfW(body,L"CrystalDiskInfo ran but produced no DiskInfo.txt file, so "
                       L"there was nothing to read. Exit code %lu.\r\n\r\nA report "
                       L"was saved as Roost Report.txt in this folder. Keep "
                       L"that file if you ask for help with this problem.\r\n",(unsigned long)code);
        add_error(L"Roost error: no CrystalDiskInfo output file",body);
        save_report(NULL);
        return;
    }
    if(had_before){
        WIN32_FILE_ATTRIBUTE_DATA fad;
        if(GetFileAttributesExW(txt,GetFileExInfoStandard,&fad)&&
           CompareFileTime(&fad.ftLastWriteTime,&before)<=0){
            wchar_t body[1024];
            wsprintfW(body,L"The DiskInfo.txt file in this folder is the old one from "
                           L"before this run; CrystalDiskInfo did not write a fresh "
                           L"one, so the old readings were not shown. Exit code %lu.\r\n\r\n"
                           L"Delete DiskInfo.txt, then run Roost again.\r\n",
                           (unsigned long)code);
            add_error(L"Roost error: stale CrystalDiskInfo output",body);
            save_report(NULL);
            return;
        }
    }

    DWORD rerr=0;
    wchar_t *wide=read_text_file(txt,&rerr);
    if(!wide){
        wchar_t body[1024];
        wsprintfW(body,L"CrystalDiskInfo wrote DiskInfo.txt, but Roost could "
                       L"not read it. Error code %lu. CrystalDiskInfo exit code %lu.\r\n\r\n"
                       L"Keep Roost Report.txt from this folder if you ask for help.\r\n",
                       (unsigned long)rerr,(unsigned long)code);
        add_error(L"Roost error: output file unreadable",body);
        save_report(NULL);
        return;
    }
    wchar_t *redacted=redact(wide);
    char *utf8=wide_to_utf8(wide);
    free(wide);
    if(!utf8){
        add_error(L"Roost error: output could not be decoded",
            L"CrystalDiskInfo wrote DiskInfo.txt, but its text could not be decoded, "
            L"so no drive information was read.\r\n\r\nKeep Roost Report.txt "
            L"from this folder if you ask for help.\r\n");
        save_report(redacted);
        free(redacted);
        return;
    }

    DriveInfo drives[MAX_DRIVES];
    int count=parse_diskinfo(utf8,drives,MAX_DRIVES);
    free(utf8);

    if(count==0){
        wchar_t body[8192]; body[0]=0;
        wchar_t b[512];
        wsprintfW(b,L"CrystalDiskInfo ran (exit code %lu) and wrote DiskInfo.txt, but "
                    L"no drive summary could be read from it.\r\n\r\nThe full output, "
                    L"with serial numbers redacted, is in Roost Report.txt in "
                    L"this folder. Keep that file if you ask for help.\r\n",
                    (unsigned long)code);
        cat_w(body,8192,b);
        add_error(L"Roost error: no drives could be read",body);
        save_report(redacted);
        free(redacted);
        return;
    }

    for(int i=0;i<count;i++){
        DriveInfo *d=&drives[i];
        wchar_t label[512]; label[0]=0;
        wchar_t wb[512];
        wsprintfW(wb,L"Drive %d: ",i+1); cat_w(label,512,wb);
        cat_a(label,512,d->model);
        if(d->letter[0]){ cat_w(label,512,L", drive letter "); cat_a(label,512,d->letter); }
        if(d->health[0]){ cat_w(label,512,L", health "); cat_a(label,512,d->health); }

        char summary[8192];
        build_drive_summary(d,summary,sizeof(summary));
        wchar_t body[8192]; body[0]=0; cat_a(body,8192,summary);
        char clabel_a[512]; copy_button_label(d,i,clabel_a,sizeof(clabel_a));
        wchar_t clabel[512]; clabel[0]=0; cat_a(clabel,512,clabel_a);

        add_container(label,body,clabel);
        cat_w(g_all_summary,65536,label); cat_w(g_all_summary,65536,L"\r\n");
        cat_w(g_all_summary,65536,body); cat_w(g_all_summary,65536,L"\r\n");
    }
    if(code!=0){
        wchar_t note[512];
        wsprintfW(note,L"Note: CrystalDiskInfo exit code was %lu, but its output "
                       L"file was read normally.\r\n\r\n",(unsigned long)code);
        cat_w(g_all_summary,65536,note);
    }
    cat_w(g_all_summary,65536,L"Full details are saved in Roost Report.txt in this folder.\r\n");
    save_report(redacted);
    free(redacted);
}


/* Copy confirmation: a small modal dialogue, because neither a
   Static status-line change nor a UIA notification was spoken by
   NVDA in use (button press announced, confirmation silent, twice).
   A modal dialogue takes focus, so NVDA reads its title and text;
   OK or Escape closes it and focus returns to the Copy button.
   The status line in the main dialogue also keeps the wording. */
static WORD *add_str(WORD *p,const wchar_t *s);
static WORD *align4(WORD *p);
static WORD *add_item(WORD *p,DWORD style,short x,short y,short cx,short cy,WORD id,const wchar_t *cls,const wchar_t *title);
static INT_PTR CALLBACK CopiedDlgProc(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp){
    (void)lp;
    if(msg==WM_INITDIALOG){ SetFocus(GetDlgItem(hwnd,IDOK)); return FALSE; }
    if(msg==WM_COMMAND){
        WORD id=LOWORD(wp);
        if(id==IDOK||id==IDCANCEL){ EndDialog(hwnd,0); return TRUE; }
    }
    return FALSE;
}
static void show_copied_dialog(HWND owner,const wchar_t *text){
    static WORD buf[4096];
    WORD *p=buf;
    DLGTEMPLATE *dt=(DLGTEMPLATE*)p;
    dt->style=WS_POPUP|WS_CAPTION|WS_SYSMENU|DS_CENTER|DS_SETFONT;
    dt->dwExtendedStyle=0; dt->cdit=2; dt->x=0; dt->y=0; dt->cx=300; dt->cy=92;
    p=(WORD*)(dt+1); *p++=0; *p++=0;
    p=add_str(p,L"Roost: copied");
    *p++=9; p=add_str(p,L"MS Shell Dlg");
    p=add_item(p,WS_CHILD|WS_VISIBLE|SS_LEFT,10,10,280,36,(WORD)-1,L"Static",text);
    p=add_item(p,WS_CHILD|WS_VISIBLE|WS_TABSTOP|BS_DEFPUSHBUTTON,205,58,85,24,IDOK,L"Button",L"&OK");
    INT_PTR r=DialogBoxIndirectParamW(GetModuleHandleW(NULL),(DLGTEMPLATE*)buf,owner,CopiedDlgProc,0);
    if(r==-1){
        /* fallback only on actual dialogue failure, and say so */
        wchar_t msg[1200];
        wsprintfW(msg,L"The confirmation dialogue could not open, so this plain message box is the fallback.\r\n\r\n%s",text);
        MessageBoxW(owner,msg,L"Roost: copied",MB_OK|MB_ICONINFORMATION);
    }
}
static void set_status(HWND hwnd,const wchar_t *text){
    SetDlgItemTextW(hwnd,ID_STATUS,text);
}

/* Copy one drive's summary (exactly the text in its box) as Unicode.
   Returns 0 on success, or the Windows error code of the stage that
   failed. Failure is reported to the user with that code, never silent. */
static DWORD copy_summary_to_clipboard(HWND hwnd,int index){
    const wchar_t *text=g_bodies[index];
    size_t bytes=(wcslen(text)+1)*sizeof(wchar_t);
    if(!OpenClipboard(hwnd)) return GetLastError();
    DWORD err=0;
    HGLOBAL mem=NULL;
    if(!EmptyClipboard()){
        err=GetLastError();
    }else if((mem=GlobalAlloc(GMEM_MOVEABLE,bytes))==NULL){
        err=GetLastError();
    }else{
        void *dst=GlobalLock(mem);
        if(!dst){
            err=GetLastError();
        }else{
            memcpy(dst,text,bytes);
            GlobalUnlock(mem);
            if(!SetClipboardData(CF_UNICODETEXT,mem))
                err=GetLastError();
            else
                mem=NULL; /* clipboard owns it now */
        }
    }
    if(mem) GlobalFree(mem);
    CloseClipboard();
    return err;
}

static INT_PTR CALLBACK DlgProc(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp){
    (void)lp;
    if(msg==WM_INITDIALOG){
        for(int i=0;i<g_drive_count;i++){
            SetDlgItemTextW(hwnd,ID_EDIT_BASE+i,g_bodies[i]);
            SendMessageW(GetDlgItem(hwnd,ID_EDIT_BASE+i),EM_SETSEL,0,0);
        }
        if(g_drive_count>0) SetFocus(GetDlgItem(hwnd,ID_EDIT_BASE));
        return FALSE; /* we set focus ourselves */
    }
    if(msg==WM_COMMAND){
        WORD id=LOWORD(wp);
        if(id==IDCANCEL||id==IDOK){ EndDialog(hwnd,0); return TRUE; }
        if(id>=ID_COPY_BASE && id<ID_COPY_BASE+MAX_DRIVES){
            int index=id-ID_COPY_BASE;
            if(index<g_drive_count){
                DWORD err=copy_summary_to_clipboard(hwnd,index);
                wchar_t status[1024];
                if(err==0){
                    /* "Copy summary for D:" -> "Copied summary for D: ..." */
                    /* copy label is "Copy summary for D:" (or drive N, model) */
                    const wchar_t *what=g_copy_labels[index];
                    const wchar_t *forp=wcsstr(what,L"for ");
                    if(forp) what=forp+4;
                    wsprintfW(status,L"Report for drive %s copied to clipboard",what);
                    set_status(hwnd,status);
                    show_copied_dialog(hwnd,status);
                    SetFocus(GetDlgItem(hwnd,id));
                }else{
                    wsprintfW(status,L"Copying failed. Error code %lu. Nothing was "
                                     L"copied; the summary is still in its box above.",
                              (unsigned long)err);
                    set_status(hwnd,status);
                    MessageBoxW(hwnd,status,L"Roost: copy failed",
                                MB_OK|MB_ICONWARNING);
                    SetFocus(GetDlgItem(hwnd,id));
                }
            }
            return TRUE;
        }
        if(id==ID_OPEN_REPORT){
            wchar_t cmd[MAX_PATH+64]; wsprintfW(cmd,L"notepad.exe \"%s\"",g_report);
            STARTUPINFOW si; ZeroMemory(&si,sizeof(si)); si.cb=sizeof(si);
            PROCESS_INFORMATION pi; ZeroMemory(&pi,sizeof(pi));
            if(CreateProcessW(NULL,cmd,NULL,NULL,FALSE,0,NULL,g_dir,&si,&pi)){
                CloseHandle(pi.hProcess); CloseHandle(pi.hThread);
            }else{
                MessageBoxW(hwnd,L"Could not open Notepad. The report is Roost Report.txt in this folder.",L"Roost",MB_OK|MB_ICONWARNING);
            }
            return TRUE;
        }
    }
    return FALSE;
}

static WORD *add_str(WORD *p,const wchar_t *s){ while(*s)*p++=(WORD)*s++; *p++=0; return p; }
static WORD *align4(WORD *p){ uintptr_t a=(uintptr_t)p; a=(a+3)&~(uintptr_t)3; return (WORD*)a; }
static WORD *add_item(WORD *p,DWORD style,short x,short y,short cx,short cy,WORD id,const wchar_t *cls,const wchar_t *title){
    p=align4(p);
    DLGITEMTEMPLATE *it=(DLGITEMTEMPLATE*)p;
    it->style=style; it->dwExtendedStyle=0; it->x=x; it->y=y; it->cx=cx; it->cy=cy; it->id=id;
    p=(WORD*)(it+1);
    p=add_str(p,cls); p=add_str(p,title); *p++=0;
    return p;
}

int WINAPI wWinMain(HINSTANCE hi,HINSTANCE prev,LPWSTR cmdline,int show){
    (void)prev; (void)cmdline; (void)show;
    wchar_t path[MAX_PATH]; GetModuleFileNameW(NULL,path,MAX_PATH);
    wchar_t *slash=wcsrchr(path,L'\\'); if(slash)*slash=0;
    wcsncpy(g_dir,path,MAX_PATH-1); g_dir[MAX_PATH-1]=0;

    collect();
    if(g_drive_count==0)
        add_container(L"Drive health error",L"No drive information was available.\r\n",L"Copy error summary");

    int edit_h = g_drive_count<=2 ? 118 : (g_drive_count<=4 ? 84 : 58);
    int label_h = 16, gap = 8, top = 10;
    int status_y = top + g_drive_count*(label_h+edit_h+gap) + 2;
    int buttons_y = status_y + 22;
    int dlg_h = buttons_y + 34;
    int dlg_w = 460;
    /* per drive (label+edit+copy button) + status + 2 buttons */
    int cdit = g_drive_count*3 + 1 + 2;

    static WORD buf[16384];
    WORD *p=buf;
    DLGTEMPLATE *dt=(DLGTEMPLATE*)p;
    dt->style=WS_POPUP|WS_CAPTION|WS_SYSMENU|DS_CENTER|DS_SETFONT;
    dt->dwExtendedStyle=0; dt->cdit=(WORD)cdit; dt->x=0; dt->y=0;
    dt->cx=(short)dlg_w; dt->cy=(short)dlg_h;
    p=(WORD*)(dt+1);
    *p++=0; *p++=0;
    p=add_str(p,L"Roost 1.0.1");
    *p++=9;
    p=add_str(p,L"MS Shell Dlg");
    int y=top;
    for(int i=0;i<g_drive_count;i++){
        /* label immediately before its edit so screen readers associate them */
        p=add_item(p,WS_CHILD|WS_VISIBLE|SS_LEFT,10,(short)y,440,(short)label_h,(WORD)-1,L"Static",g_labels[i]);
        y+=label_h;
        p=add_item(p,WS_CHILD|WS_VISIBLE|WS_TABSTOP|WS_BORDER|WS_VSCROLL|ES_MULTILINE|ES_READONLY|ES_AUTOVSCROLL,
            10,(short)y,335,(short)edit_h,(WORD)(ID_EDIT_BASE+i),L"Edit",L"");
        /* copy button beside its box; creation order is tab order, so it
           follows its drive's box and precedes the next drive */
        p=add_item(p,WS_CHILD|WS_VISIBLE|WS_TABSTOP|BS_PUSHBUTTON,
            355,(short)y,95,30,(WORD)(ID_COPY_BASE+i),L"Button",g_copy_labels[i]);
        y+=edit_h+gap;
    }
    p=add_item(p,WS_CHILD|WS_VISIBLE|SS_LEFT|SS_NOTIFY,10,(short)status_y,440,16,ID_STATUS,L"Static",
        L"");
    p=add_item(p,WS_CHILD|WS_VISIBLE|WS_TABSTOP|BS_PUSHBUTTON,250,(short)buttons_y,95,22,ID_OPEN_REPORT,L"Button",L"&Open report");
    p=add_item(p,WS_CHILD|WS_VISIBLE|WS_TABSTOP|BS_DEFPUSHBUTTON,355,(short)buttons_y,95,22,IDOK,L"Button",L"&Close");

    INT_PTR r=DialogBoxIndirectParamW(hi,(DLGTEMPLATE*)buf,NULL,DlgProc,0);
    if(r==-1){
        /* fallback only on actual dialogue failure, and say so */
        static wchar_t msg[70000];
        wsprintfW(msg,L"The Roost dialogue could not open, so this plain message box is the fallback.\r\n\r\n%s",g_all_summary);
        MessageBoxW(NULL,msg,L"Roost",MB_OK|MB_ICONWARNING);
    }
    return 0;
}
#endif /* _WIN32 */
