// Collect raw ADC + charger settings during periodic CE power status refresh.
typedef unsigned U;
typedef unsigned short W;
extern const struct TraceAPI {
    U (*module)(U,W*,U);
    U (*create)(const W*,U,U,U,U,U,U);
    U (*write)(U,const void*,U,U*,U);
    U (*close)(U);
    U (*ticks)(void);
    void (*sleep)(U);
    U (*window)(U,const W*,const W*,U,int,int,int,int,U,U,U,U);
    U (*reg)(const W*,U,const W*,U);
    U (*unreg)(U);
    U (*error)(void);
    void (*quit)(U,U);
    U (*update)(U);
    U (*settext)(U,const W*);
    U (*read)(U,void*,U,U*,U);
    void *(*alloc)(U,U);
    U (*thread)(U,U,U (*)(U*),U*,U,U*);
    U (*status)(U*,U,U);
    U (*wait)(U,U);
} imports;
#define api imports
static void finish(const W *message,U code){
    U h=api.window(8,L"STATIC",message,0x90800201,80,140,460,64,0,0,0,0);
    if(h)api.update(h);
    api.sleep(2800);api.quit(0x42,code);
}
static U refresh(U *p){
    for(U i=0;i<12;i++,p+=32){
        p[0]=api.ticks();
        p[1]=api.status(p+8,96,1);
        p[2]=api.ticks();
        api.sleep(850);
    }
    return 0;
}
__attribute__((section(".start"))) void entry(void){
    W path[260]; U n=api.module(0,path,260);
    if(n>=260)return finish(L"Path error",1);
    while(n && path[n-1]!='\\' && path[n-1]!='/')n--;
    if(!n||n>240)return finish(L"No directory",2);
    U *p=api.alloc(64,4096+12000*96);
    if(!p)return finish(L"Memory error",3);
    U f=~0u;
    for(U i=0;i<100;i++){
        for(U j=0;j<10;j++)path[n+j]=L"REG00.BIN"[j];
        path[n+3]+=i/10;path[n+4]+=i%10;
        f=api.create(path,0x40000000,0,0,1,128,0);
        if(f!=~0u)break;
    }
    if(f==~0u)return finish(L"SD error",4);
    U h=api.window(8,L"STATIC",L"BYTRACE    READING    KEEP SD",0x90800201,80,140,460,64,0,0,0,0);
    if(h)api.update(h);
    p[0]=0x31525942;
    for(U j=0;j<12;j++)path[n+j]=L"ByTrace.dll"[j];
    U drv=api.reg(L"BYP",0,path,0);
    if(!drv || drv==~0u){p[1]=1;p[2]=api.error();}
    else{
        U d=api.create(L"BYP0:",0x80000000,0,0,3,0,0);
        if(d==~0u){p[1]=2;p[2]=api.error();}
        else{
            U id=0,t=api.thread(0,0,refresh,p+32,0,&id);
            if(!t)p[5]=api.error();
            U now=api.ticks();
            for(U i=0;i<12000 && api.ticks()-now<12000;i++){
                U *r=p+1024+i*24,count=0;
                if(!api.read(d,r,96,&count,0) || count!=96){
                    p[1]=3;p[2]=api.error();p[4]=r[1];break;
                }
                p[3]++;
                api.sleep(1);
            }
            if(t){api.wait(t,~0u);api.close(t);}
            api.close(d);
        }
        if(!api.unreg(drv))p[6]=api.error();
    }
    U size=4096+96*p[3],written=0;
    U ok=api.write(f,p,size,&written,0) && written==size;
    if(!api.close(f)||!ok)return finish(L"SD write error",5);
    finish(p[1]?L"BYTRACE   CHECK LOG":L"BYTRACE   DONE",0);
}
