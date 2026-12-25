// Derail saat tabrakan + rel rusak - GTA SA Android 2.00 (32-bit), untuk AML
#include <mod/amlmod.h>
#include <mod/logger.h>
#include <stdint.h>
#include <stdio.h>
#include <math.h>

MYMOD(com.derail.gtasa, Derail Tabrakan, 0.8, Derail)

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
static void* pending[8];
static uint32_t* timeMs;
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

static void Queue(void* engine)
{
    for(void* p : pending) if(p == engine) return;
    for(void*& p : pending) if(!p) { p = engine; return; }
}

DECL_HOOKv(DamageRecord, void* self, float impulse, void* other, void* col, float extra)
{
    DamageRecord(self, impulse, other, col, extra);

    void* train = IsTrain(self) ? self : (IsTrain(other) ? other : NULL);
    if(!train || impulse < 20.0f) return;

    bool duaKereta = IsTrain(self) && IsTrain(other);
    // gerbong dalam satu rangkaian jangan dihitung tabrakan
    if(duaKereta && FindEngine(self) == FindEngine(other)) return;
    if(!duaKereta && (AT(train, uint16_t, OFF_TRAINFLAGS) & F_DERAILED)) return;

    float kmh = fmaxf(Kmh(self), Kmh(other));
    Log(duaKereta ? "benturan kereta-kereta" : "benturan", impulse, kmh);
    if(impulse >= minImpulse && kmh >= minKmh)
    {
        if(IsTrain(self))  Queue(FindEngine(self));
        if(IsTrain(other)) Queue(FindEngine(other));
    }
}

// ---- hapus bangkai kereta ----
struct Wreck { void* engine; uint32_t start, seen; };
static Wreck wrecks[16];
static float detikHapus = 130.0f;
static void (*RemoveTrain)(void*);
static void* (*PlayerVehicle)(int, bool);

static void AddWreck(void* e)
{
    for(Wreck& w : wrecks) if(!w.engine) { w = { e, *timeMs, *timeMs }; return; }
}

// ---- rel rusak ----
struct Titik { float x, y, z; uint32_t dibuat; };
static Titik rusak[8];
static int nomor;
static void* (*PlayerPed)(int);
static float diamX, diamY;
static uint32_t mulaiDiam;
static bool sudahPasang;

// berdiri diam 5 detik = pasang titik rel rusak
static void CekPasangRusak()
{
    uint32_t now = *timeMs;
    void* ped = PlayerPed(-1);
    float* m = ped ? AT(ped, float*, 0x14) : NULL;
    if(!m || PlayerVehicle(-1, false)) { mulaiDiam = now; return; }

    if(fabsf(m[12] - diamX) > 0.5f || fabsf(m[13] - diamY) > 0.5f)
    {
        diamX = m[12]; diamY = m[13];
        mulaiDiam = now;
        sudahPasang = false;
    }
    else if(!sudahPasang && now - mulaiDiam > 5000)
    {
        rusak[nomor] = { m[12], m[13], m[14], now };
        nomor = (nomor + 1) % 8;
        sudahPasang = true;
        Log("rel rusak dipasang", 0.0f, 0.0f);
    }
}

static void CekRelRusak(void* self)
{
    float* m = AT(self, float*, 0x14);
    if(!m || Kmh(self) < minKmh) return;
    for(Titik& t : rusak)
    {
        if(!t.dibuat || *timeMs - t.dibuat > 120000) continue;
        if(fabsf(m[12] - t.x) > 4.0f || fabsf(m[13] - t.y) > 4.0f ||
           fabsf(m[14] - t.z) > 4.0f) continue;
        void* engine = FindEngine(self);
        if(!(AT(engine, uint16_t, OFF_TRAINFLAGS) & F_DERAILED)) Queue(engine);
    }
}

DECL_HOOKv(TrainGen)
{
    TrainGen();
    CekPasangRusak();
    uint32_t now = *timeMs;
    void* car = PlayerVehicle(-1, false);
    for(Wreck& w : wrecks)
    {
        if(!w.engine) continue;
        // sudah dihapus game sendiri
        if(now - w.seen > 200) { w.engine = NULL; continue; }
        if(detikHapus <= 0 || now - w.start < detikHapus * 1000) continue;
        if(IsTrain(car) && FindEngine(car) == w.engine) continue;
        Log("hapus bangkai", 0.0f, 0.0f);
        RemoveTrain(w.engine);
        w.engine = NULL;
    }
}

// ---- cek tabrakan sendiri lewat jarak antar gerbong ----
struct Car { void* car; uint32_t seen; };
static Car cars[64];

static void CekTabrakan(void* self)
{
    uint32_t now = *timeMs;
    Car* slot = NULL;
    for(Car& c : cars)
    {
        if(c.car == self) { slot = &c; break; }
        if(!slot && (!c.car || now - c.seen > 100)) slot = &c;
    }
    if(!slot) return;
    *slot = { self, now };

    float* m = AT(self, float*, 0x14);
    if(!m) return;
    void* engine = FindEngine(self);

    for(Car& c : cars)
    {
        if(!c.car || c.car == self || now - c.seen > 100 || !IsTrain(c.car)) continue;
        void* lain = FindEngine(c.car);
        if(lain == engine) continue;
        float* n = AT(c.car, float*, 0x14);
        if(!n) continue;

        float dx = n[12] - m[12], dy = n[13] - m[13], dz = n[14] - m[14];
        float depan   = dx * m[4] + dy * m[5] + dz * m[6];   // searah rel
        float samping = dx * m[0] + dy * m[1] + dz * m[2];   // rel sebelah jangan kena
        if(fabsf(depan) > 18.0f || fabsf(samping) > 2.5f || fabsf(dz) > 3.0f) continue;

        float kmh = fmaxf(Kmh(self), Kmh(c.car));
        if(kmh < minKmh) continue;
        if((AT(engine, uint16_t, OFF_TRAINFLAGS) & F_DERAILED) &&
           (AT(lain,   uint16_t, OFF_TRAINFLAGS) & F_DERAILED)) continue;
        Log("tabrakan jarak", fabsf(depan), kmh);
        Queue(engine);
        Queue(lain);
    }
}

DECL_HOOKv(TrainProcess, void* self)
{
    CekTabrakan(self);
    CekRelRusak(self);
    void* engine = FindEngine(self);
    for(void*& p : pending)
    {
        if(p != engine) continue;
        if(!(AT(engine, uint16_t, OFF_TRAINFLAGS) & F_DERAILED))
        {
            Log("ANJLOK", 0.0f, Kmh(self));
            Derail(engine);
            AddWreck(engine);
        }
        p = NULL;
    }
    TrainProcess(self);
    for(Wreck& w : wrecks) if(w.engine == engine) w.seen = *timeMs;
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
            sscanf(line, "hapus=%f", &detikHapus);
        }
        fclose(f);
    }

    void* h = aml->GetLibHandle("libGTASA.so");
    if(!h) return;
    uintptr_t vt   = (uintptr_t)aml->GetSym(h, "_ZTV6CTrain");
    uintptr_t find = (uintptr_t)aml->GetSym(h, "_ZN6CTrain10FindEngineEPS_");
    uintptr_t dmg  = (uintptr_t)aml->GetSym(h, "_ZN9CPhysical21SetDamagedPieceRecordEfP7CEntityR9CColPointf");
    uintptr_t proc = (uintptr_t)aml->GetSym(h, "_ZN6CTrain14ProcessControlEv");
    timeMs = (uint32_t*)aml->GetSym(h, "_ZN6CTimer22m_snTimeInMillisecondsE");
    if(!vt || !find || !dmg || !proc || !timeMs) { Log("GAGAL: simbol tidak ada", 0, 0); return; }

    trainVtbl = vt + 8;
    FindEngine = (void*(*)(void*))find;
    uintptr_t gen = (uintptr_t)aml->GetSym(h, "_ZN6CTrain27DoTrainGenerationAndRemovalEv");
    RemoveTrain   = (void(*)(void*))aml->GetSym(h, "_ZN6CTrain21RemoveOneMissionTrainEPS_");
    PlayerVehicle = (void*(*)(int, bool))aml->GetSym(h, "_Z17FindPlayerVehicleib");
    if(!gen || !RemoveTrain || !PlayerVehicle) { Log("GAGAL: simbol tidak ada", 0, 0); return; }
    PlayerPed = (void*(*)(int))aml->GetSym(h, "_Z13FindPlayerPedi");
    if(!PlayerPed) { Log("GAGAL: FindPlayerPed tidak ada", 0, 0); return; }
    HOOK(TrainGen, gen);
    HOOK(DamageRecord, dmg);
    HOOK(TrainProcess, proc);
    Log("plugin aktif v8", minImpulse, minKmh);
}
