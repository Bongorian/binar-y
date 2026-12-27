// WinCE stream driver for H7800 / i.MX28. No caller-supplied addresses,
// control requests, register writes or interrupts. Read exactly one snapshot.
typedef unsigned U;
typedef unsigned short W;
typedef const volatile U *Regs;
typedef Regs (*Map)(unsigned long long,U,U);
typedef void (*Unmap)(Regs,U);
typedef struct {U module; Regs adc,pwr; Unmap unmap; U err;} Context;
extern const struct DriverAPI {
    U (*load)(const W*);
    void* (*resolve)(U,const W*);
    U (*release)(U);
    void* (*alloc)(U,U);
    U (*free)(void*);
    U (*ticks)(void);
} imports;
__attribute__((section(".start"))) U entry(U module,U why,U reserved){return 1;}
Context *BYP_Init(U context,U bus){
    Context *c=imports.alloc(64,sizeof(Context));
    if(!c)return 0;
    c->err=1;
    c->module=imports.load(L"ceddk.dll");
    if(!c->module)return c;
    c->err=2;
    Map map=(Map)imports.resolve(c->module,L"MmMapIoSpace");
    c->unmap=(Unmap)imports.resolve(c->module,L"MmUnmapIoSpace");
    if(!map || !c->unmap)return c;
    c->err=3;
    c->adc=map(0x80050000ULL,4096,0);
    if(!c->adc)return c;
    c->err=4;
    c->pwr=map(0x80044000ULL,4096,0);
    if(c->pwr)c->err=0;
    return c;
}
U BYP_Deinit(Context *c){
    if(c->pwr)c->unmap(c->pwr,4096);
    if(c->adc)c->unmap(c->adc,4096);
    if(c->module)imports.release(c->module);
    imports.free(c);
    return 1;
}
Context *BYP_Open(Context *c,U access,U share){return c;}
U BYP_Close(Context *c){return 1;}
U BYP_Read(Context *c,U *p,U size){
    if(!p || size!=96 || ((U)p&3))return ~0u;
    p[0]=imports.ticks();
    p[1]=c->err;
    if(c->err)return 8;
    Regs a=c->adc, b=c->pwr;
    p[2]=a[8]; p[3]=a[80]; // CTRL2, CTRL4
    p[4]=a[0]; p[5]=a[4];
    for(U i=0;i<8;i++)p[6+i]=a[20+4*i];
    p[14]=a[8]; p[15]=a[80];
    p[16]=b[12]; p[17]=b[48]; p[18]=b[56]; p[19]=b[4];
    for(U i=0;i<4;i++)p[20+i]=a[52+4*i];
    return size;
}
U BYP_Write(U c,U p,U n){return ~0u;}
U BYP_Seek(U c,U offset,U how){return ~0u;}
U BYP_IOControl(U c,U code,U in,U ins,U out,U outs,U ret){return 0;}
void BYP_PowerUp(U c){}
void BYP_PowerDown(U c){}
