// Derail saat tabrakan - GTA SA Android 2.00 (32-bit), untuk AML
#include <mod/amlmod.h>
#include <mod/logger.h>
#include <stdint.h>
#include <stdio.h>
#include <math.h>

MYMOD(com.derail.gtasa, Derail Tabrakan, 0.4, Derail)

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
static float maxJarak = 17.0f, maxSamping = 2.5f;
struct Seen { void* car; void* engine; float x, y, z, kmh; uint32_t t; };
static Seen seen[64];
static void* (*FindEngine)(void*);

#define AT(p, T, off) (*(T*)((uintptr_t)(p) + (off)))

static void Log(const char* txt, float a, float b);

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

// Deteksi sendiri tabrakan antar kereta (juga kereta NPC)
static void CheckTrains(void* self, void* engine)
{
    float* m = AT(self, float*, 0x14);
    if(!m) return;
    float* pos = m + 12;      // posisi
    float* fwd = m + 4;       // arah depan
    float kmh = Kmh(self);
    uint32_t now = *timeMs;
    Seen* slot = &seen[0];

    for(Seen& s : seen)
    {
        if(s.car == self) { slot = &s; continue; }
        if(slot->car != self && s.t < slot->t) slot = &s;
        if(!s.car || s.engine == engine || now - s.t > 200) continue;

        float dx = s.x - pos[0], dy = s.y - pos[1], dz = s.z - pos[2];
        float depan = dx * fwd[0] + dy * fwd[1] + dz * fwd[2];
        float samping2 = dx*dx + dy*dy + dz*dz - depan*depan;
        // rel sebelah tidak dihitung
        if(fabsf(depan) > maxJarak || samping2 > maxSamping * maxSamping) continue;
        if(fmaxf(kmh, s.kmh) < minKmh) continue;

        bool a = !(AT(self, uint16_t, OFF_TRAINFLAGS) & F_DERAILED);
        if(a) { Log("tabrakan kereta", 0.0f, fmaxf(kmh, s.kmh)); Queue(engine); }
        Queue(s.engine); // kalau sudah anjlok, tidak berpengaruh
    }
    *slot = { self, engine, pos[0], pos[1], pos[2], kmh, now };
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
    if(impulse >= minImpulse && kmh >= minKmh)
    {
        if(IsTrain(self))  Queue(FindEngine(self));
        if(IsTrain(other)) Queue(FindEngine(other));
    }
}

// ---- hapus bangkai kereta ----
struct Wreck { void* engine; uint32_t start, seen; };
static Wreck wrecks[16];
static float detikHapus = 30.0f;
static void (*RemoveTrain)(void*);
static void* (*PlayerVehicle)(int, bool);

static void AddWreck(void* e)
{
    for(Wreck& w : wrecks) if(!w.engine) { w = { e, *timeMs, *timeMs }; return; }
}

DECL_HOOKv(TrainGen)
{
    TrainGen();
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

DECL_HOOKv(TrainProcess, void* self)
{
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
    CheckTrains(self, engine);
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
            sscanf(line, "jarak=%f", &maxJarak);
            sscanf(line, "samping=%f", &maxSamping);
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
    HOOK(TrainGen, gen);
    HOOK(DamageRecord, dmg);
    HOOK(TrainProcess, proc);
    Log("plugin aktif v4", minImpulse, minKmh);
}
