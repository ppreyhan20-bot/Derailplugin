// Suara palang pintu - GTA SA Android 2.00 (32-bit), untuk AML
#include <mod/amlmod.h>
#include <mod/logger.h>
#include <stdint.h>
#include <stdio.h>
#include <math.h>
#include <time.h>
#include <atomic>
#include <SLES/OpenSLES.h>
#include <SLES/OpenSLES_Android.h>
#include "suara.h"

MYMOD(com.palang.gtasa, Suara Palang, 1.1, Derail)

#define DIR_MODS "/sdcard/Android/data/com.rockstargames.gtasa/mods/"
#define AT(p, T, off) (*(T*)((uintptr_t)(p) + (off)))

static float jarakBel = 40.0f;
static std::atomic<uint32_t> lastNear(0);
static std::atomic<bool> ringing(false);
static SLAndroidSimpleBufferQueueItf queue;
static void* (*PlayerPed)(int);
static void* (*PlayerVehicle)(int, bool);
static uintptr_t trainVtbl;

static void Log(const char* txt)
{
    FILE* f = fopen(DIR_MODS "palang.log", "a");
    if(!f) return;
    fprintf(f, "%s\n", txt);
    fclose(f);
}

static uint32_t NowMs()
{
    timespec t; clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec * 1000u + t.tv_nsec / 1000000;
}

static void BellDone(SLAndroidSimpleBufferQueueItf q, void*)
{
    if(NowMs() - lastNear < 500) (*q)->Enqueue(q, bel, sizeof(bel));
    else ringing = false;
}

#define CEK(x) if((x) != SL_RESULT_SUCCESS) { Log("audio gagal: " #x); return false; }

static bool InitBell()
{
    SLObjectItf engObj, mixObj, plObj;
    SLEngineItf eng;
    SLPlayItf play;
    SLAndroidSimpleBufferQueueItf q;
    CEK(slCreateEngine(&engObj, 0, NULL, 0, NULL, NULL));
    CEK((*engObj)->Realize(engObj, SL_BOOLEAN_FALSE));
    CEK((*engObj)->GetInterface(engObj, SL_IID_ENGINE, &eng));
    CEK((*eng)->CreateOutputMix(eng, &mixObj, 0, NULL, NULL));
    CEK((*mixObj)->Realize(mixObj, SL_BOOLEAN_FALSE));

    SLDataLocator_AndroidSimpleBufferQueue loc = { SL_DATALOCATOR_ANDROIDSIMPLEBUFFERQUEUE, 1 };
    SLDataFormat_PCM fmt = { SL_DATAFORMAT_PCM, 1, SL_SAMPLINGRATE_44_1,
        SL_PCMSAMPLEFORMAT_FIXED_16, SL_PCMSAMPLEFORMAT_FIXED_16,
        SL_SPEAKER_FRONT_CENTER, SL_BYTEORDER_LITTLEENDIAN };
    SLDataSource src = { &loc, &fmt };
    SLDataLocator_OutputMix om = { SL_DATALOCATOR_OUTPUTMIX, mixObj };
    SLDataSink sink = { &om, NULL };
    const SLInterfaceID ids[] = { SL_IID_ANDROIDSIMPLEBUFFERQUEUE };
    const SLboolean req[] = { SL_BOOLEAN_TRUE };
    CEK((*eng)->CreateAudioPlayer(eng, &plObj, &src, &sink, 1, ids, req));
    CEK((*plObj)->Realize(plObj, SL_BOOLEAN_FALSE));
    CEK((*plObj)->GetInterface(plObj, SL_IID_PLAY, &play));
    CEK((*plObj)->GetInterface(plObj, SL_IID_ANDROIDSIMPLEBUFFERQUEUE, &q));
    CEK((*q)->RegisterCallback(q, BellDone, NULL));
    CEK((*play)->SetPlayState(play, SL_PLAYSTATE_PLAYING));
    queue = q;
    return true;
}

static void CheckBell(void* train)
{
    if(fabsf(AT(train, float, 0x5B8)) * 180.0f < 5.0f) return; // kereta diam
    void* ped = PlayerPed(-1);
    void* car = PlayerVehicle(-1, false);
    if(!ped || (car && AT(car, uintptr_t, 0) == trainVtbl)) return;
    float* a = AT(train, float*, 0x14);
    float* b = AT(ped, float*, 0x14);
    if(!a || !b) return;
    float dx = a[12]-b[12], dy = a[13]-b[13], dz = a[14]-b[14];
    if(dx*dx + dy*dy + dz*dz > jarakBel*jarakBel) return;

    static bool siap = false, dicoba = false;
    if(!dicoba) { dicoba = true; siap = InitBell(); Log(siap ? "audio siap" : "audio mati"); }
    if(!siap) return;
    lastNear = NowMs();
    if(!ringing.exchange(true)) (*queue)->Enqueue(queue, bel, sizeof(bel));
}

DECL_HOOKv(TrainProcess, void* self)
{
    TrainProcess(self);
    CheckBell(self);
}

ON_MOD_LOAD()
{
    FILE* f = fopen(DIR_MODS "palang.ini", "r");
    if(f)
    {
        char line[64];
        while(fgets(line, sizeof(line), f)) sscanf(line, "bel=%f", &jarakBel);
        fclose(f);
    }
    void* h = aml->GetLibHandle("libGTASA.so");
    if(!h) return;
    uintptr_t vt   = (uintptr_t)aml->GetSym(h, "_ZTV6CTrain");
    uintptr_t proc = (uintptr_t)aml->GetSym(h, "_ZN6CTrain14ProcessControlEv");
    PlayerPed     = (void*(*)(int))aml->GetSym(h, "_Z13FindPlayerPedi");
    PlayerVehicle = (void*(*)(int, bool))aml->GetSym(h, "_Z17FindPlayerVehicleib");
    if(!vt || !proc || !PlayerPed || !PlayerVehicle) { Log("GAGAL: simbol tidak ada"); return; }
    trainVtbl = vt + 8;
    HOOK(TrainProcess, proc);
    Log("palang aktif v2");
}
