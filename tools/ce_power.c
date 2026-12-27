// Windows CE ARM, read-only battery API. No driver, MMIO or power settings.
typedef unsigned U;
typedef unsigned short W;
typedef U (*Status)(void *,U,U);
struct Imports {
    U (*module)(U,W*,U);
    U (*create)(const W*,U,U,U,U,U,U);
    U (*write)(U,const void*,U,U*,U);
    U (*close)(U);
    U (*ticks)(void);
    void (*sleep)(U);
    U (*window)(U,const W*,const W*,U,int,int,int,int,U,U,U,U);
    U (*load)(const W*);
    Status (*resolve)(U,const W*);
    U (*error)(void);
    void (*quit)(U,U);
    U (*update)(U);
    U (*settext)(U,const W*);
};
#define api (*(const struct Imports *)0x12080)
static void finish(const W *message,U code) {
    U h=api.window(8,L"STATIC",message,0x90800201,80,140,460,64,0,0,0,0);
    if(h) api.update(h);
    api.sleep(2500);
    api.quit(0x42,code);
}
__attribute__((section(".start"))) void entry(void) {
    W path[260];
    U n=api.module(0,path,260);
    if(n>=260) return finish(L"Path too long",1);
    while(n && path[n-1]!='\\' && path[n-1]!='/') n--;
    if(!n || n>245) return finish(L"No app directory",1);
    U lib=api.load(L"coredll.dll");
    Status get=lib?api.resolve(lib,L"GetSystemPowerStatusEx2"):0;
    if(!get) return finish(L"GetSystemPowerStatusEx2 unavailable",2);
    U f=~0u;
    for(U i=0;i<100;i++){
        for(U j=0;j<10;j++) path[n+j]=L"BAT00.BIN"[j];
        path[n+3]+=(W)(i/10);
        path[n+4]+=(W)(i%10);
        f=api.create(path,0x40000000,0,0,1,128,0); // CREATE_NEW
        if(f!=~0u) break;
        if(api.error()!=80 && api.error()!=183) break;
    }
    if(f==~0u) return finish(L"Cannot create BATxx.BIN",3);
    U h=api.window(8,L"STATIC",L"BYPOWER",0x90800201,80,140,460,64,0,0,0,0);
    U valid=0;
    for(U i=0;i<=25;i++){
        if(h){
            W msg[30]; for(U j=0;j<30;j++) msg[j]=L"BYPOWER    00 / 26    KEEP SD"[j];
            msg[11]+=(i+1)/10;
            msg[12]+=(i+1)%10;
            api.settext(h,msg);
            api.update(h);
        }
        U row[32],written=0;
        for(U j=0;j<32;j++) row[j]=0;
        row[0]=0x31435942; row[1]=i; row[2]=api.ticks();
        row[3]=get(row+8,96,1);
        if(!row[3]) row[4]=api.error();
        if(row[3]>=48 && row[3]<=96) valid++;
        if(!api.write(f,row,sizeof row,&written,0) || written!=sizeof row){
            api.close(f);
            return finish(L"SD write failed",4);
        }
        if(i<25) api.sleep(1000);
    }
    if(!api.close(f)) return finish(L"SD close failed",5);
    finish(valid==26?L"DONE - SD log saved":L"DONE - incomplete API data",0);
}
