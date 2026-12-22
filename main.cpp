// Derail saat tabrakan - GTA SA Android 2.00 (32-bit), untuk AML
#include <mod/amlmod.h>
#include <mod/logger.h>
#include <stdint.h>
#include <stdio.h>
#include <math.h>

MYMOD(com.derail.gtasa, Derail Tabrakan, 0.1, Derail)

#define DIR_MODS "/sdcard/Android/data/com.rockstargames.gtasa/mods/"

// Offset diambil dari libGTASA.so (32-bit)
#define OFF_PHYS_FLAGS  0x44
#define OFF_SPEED       0x5B8
#define OFF_TRAINFLAGS  0x5CC
#define OFF_NEXT        0x5E8
#define F_DERAILED      0x100

static float minImpulse = 200.0f;
static float minKmh     = 20.0f;
static uintptr_t trainVtbl;
static void* pending;
static void* (*FindEngine)(void*);

#define AT(p, T, off) (*(T*)((uintptr_t)(p) + (off)))

static void Log(const char* txt, float a, float b)
{
    FILE* f = fopen(DIR_MODS "derail.log", "a");
    if(!f) return;
    fprintf(f, "%s impulse=%.1f kmh=%.1f\n", txt, a, b);
    fclose(f);
}

static bool IsTrain(void* e) { return e && AT(e, uintptr_t, 0) == trainVtbl; }
static float Kmh(void* t)    { return IsTrain(t) ? fabsf(AT(t, float, OFF_SPEED)) * 180.0f : 0.0f; }

// Sama persis dengan cara game menganjlokkan kereta
static void Derail(void* engine)
{
    for(void* c = engine; c; c = AT(c, void*, OFF_NEXT))
    {
        AT(c, uint16_t, OFF_TRAINFLAGS) |= F_DERAILED;
        AT(c, uint32_t, OFF_PHYS_FLAGS) &= 0xFFFDFFFB;
        void** vt = AT(c, void**, 0);
        ((void(*)(void*, bool))vt[5])(c, false); // SetIsStatic(false)
    }
}

DECL_HOOKv(DamageRecord, void* self, float impulse, void* other, void* col, float extra)
{
    DamageRecord(self, impulse, other, col, extra);

    void* train = IsTrain(self) ? self : (IsTrain(other) ? other : NULL);
    if(!train || impulse < 20.0f) return;
    if(IsTrain(self) && IsTrain(other) && FindEngine(self) == FindEngine(other)) return;
    if(AT(train, uint16_t, OFF_TRAINFLAGS) & F_DERAILED) return;

    float kmh = fmaxf(Kmh(self), Kmh(other));
    Log("benturan", impulse, kmh);
    if(impulse >= minImpulse && kmh >= minKmh) pending = FindEngine(train);
}

DECL_HOOKv(TrainProcess, void* self)
{
    if(pending && FindEngine(self) == pending)
    {
        Log("ANJLOK", 0.0f, Kmh(self));
        Derail(pending);
        pending = NULL;
    }
    TrainProcess(self);
}

ON_MOD_LOAD()
{
    logger->SetTag("Derail");
    FILE* f = fopen(DIR_MODS "derail.ini", "r");
    if(f)
    {
        char line[64];
        while(fgets(line, sizeof(line), f))
        {
            sscanf(line, "impulse=%f", &minImpulse);
            sscanf(line, "kmh=%f", &minKmh);
        }
        fclose(f);
    }

    void* h = aml->GetLibHandle("libGTASA.so");
    if(!h) return;
    uintptr_t vt   = (uintptr_t)aml->GetSym(h, "_ZTV6CTrain");
    uintptr_t find = (uintptr_t)aml->GetSym(h, "_ZN6CTrain10FindEngineEPS_");
    uintptr_t dmg  = (uintptr_t)aml->GetSym(h, "_ZN9CPhysical21SetDamagedPieceRecordEfP7CEntityR9CColPointf");
    uintptr_t proc = (uintptr_t)aml->GetSym(h, "_ZN6CTrain14ProcessControlEv");
    if(!vt || !find || !dmg || !proc) { Log("GAGAL: simbol tidak ada", 0, 0); return; }

    trainVtbl = vt + 8;
    FindEngine = (void*(*)(void*))find;
    HOOK(DamageRecord, dmg);
    HOOK(TrainProcess, proc);
    Log("plugin aktif", minImpulse, minKmh);
}
