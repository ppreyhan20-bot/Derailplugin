// TrainDerail.cpp - kerangka plugin derailment kereta untuk GTA SA Android 2.00 (ARMv7)
// Pola sama seperti libRailRoadSfx.so: OnModLoad + MSHookFunction (Substrate).
//
// SEMUA nilai bertanda TODO harus diisi/diverifikasi untuk libGTASA.so v2.00.
// Tanpa itu, game akan crash. Jangan tebak-tebak offset.

#include <stdint.h>
#include <dlfcn.h>
#include <unistd.h>
#include <stdio.h>
#include <string.h>

// ---- Substrate (diekspor oleh libSubstrate / dipakai mod lain) ----
extern "C" void MSHookFunction(void* symbol, void* replace, void** result);

// ---- TODO: isi dari analisis libGTASA.so 2.00 ----
static const uintptr_t OFF_CTrain_ProcessControl = 0x0;  // TODO: offset fungsi CTrain::ProcessControl
static const uint32_t  TRAIN_FLAGS_OFFSET        = 0x0;  // TODO: offset field flag di objek CTrain
static const uint32_t  TRAIN_NOT_ON_TRACK_BIT    = 0x0;  // TODO: bit "tidak di rel" (derailed)
static const uint32_t  TRAIN_SPEED_OFFSET        = 0x0;  // TODO: offset kecepatan kereta (float)

static uintptr_t g_base = 0;
static void (*orig_ProcessControl)(void* train) = nullptr;

// Pemicu: dipakai file trigger sederhana, karena tidak ada PC.
// Buat file /sdcard/derail.now (misal pakai file manager) untuk menjatuhkan kereta.
static bool ShouldDerail() {
    return access("/sdcard/derail.now", F_OK) == 0;
}

static void hook_ProcessControl(void* train) {
    if (ShouldDerail() && TRAIN_FLAGS_OFFSET != 0) {
        uint32_t* flags = (uint32_t*)((uintptr_t)train + TRAIN_FLAGS_OFFSET);
        *flags |= (1u << TRAIN_NOT_ON_TRACK_BIT);   // lepas dari rel -> fisika kendaraan biasa
        // Opsional: dorong ke samping saat lepas rel (TODO setelah dasar jalan)
    }
    orig_ProcessControl(train);
}

// Ambil base address libGTASA.so dari /proc/self/maps
static uintptr_t GetLibBase(const char* name) {
    FILE* f = fopen("/proc/self/maps", "r");
    if (!f) return 0;
    char line[512];
    uintptr_t base = 0;
    while (fgets(line, sizeof(line), f)) {
        if (strstr(line, name)) { sscanf(line, "%lx", &base); break; }
    }
    fclose(f);
    return base;
}

extern "C" void OnModLoad() {
    g_base = GetLibBase("libGTASA.so");
    if (!g_base || OFF_CTrain_ProcessControl == 0) return;  // aman: tidak hook kalau offset kosong
    // Alamat Thumb: tambahkan +1 bila fungsi Thumb (cek di disassembler)
    MSHookFunction((void*)(g_base + OFF_CTrain_ProcessControl),
                   (void*)hook_ProcessControl,
                   (void**)&orig_ProcessControl);
}
