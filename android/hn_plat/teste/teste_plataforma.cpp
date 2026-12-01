// Teste da hn_plat no Android: usa as funções do PS4 como o app usa (VideoOut, Pad, AudioOut, ImeDialog,
// Kernel) e mostra tudo na tela, sem depender do resto do app. Entra no APK com build_apk.ps1 -SoPlataforma.
#include <orbis/libkernel.h>
#include <orbis/VideoOut.h>
#include <orbis/Pad.h>
#include <orbis/AudioOut.h>
#include <orbis/ImeDialog.h>
#include <orbis/UserService.h>
#include <stdio.h>
#include <string.h>
#include <math.h>
#include <pthread.h>
#include <sys/stat.h>
#include "hn_plat.h"

extern "C" int hn_app_main(void);

static void ret(uint32_t* q, int x, int y, int w, int h, uint32_t c) {
    for (int j = y; j < y + h; j++) if (j >= 0 && j < 1080) for (int i = x; i < x + w; i++) if (i >= 0 && i < 1920) q[j * 1920 + i] = c;
}
static volatile int bipe = 0;
static void* somThread(void*) {
    int porta = sceAudioOutOpen(255, 0, 0, 256, 48000, 1);
    int16_t bloco[512]; double fase = 0;
    for (;;) {
        for (int i = 0; i < 256; i++) {
            int16_t v = 0;
            if (bipe > 0) { v = (int16_t)(sin(fase) * 6000); fase += 2 * 3.14159265 * 660 / 48000; }
            bloco[i * 2] = bloco[i * 2 + 1] = v;
        }
        if (bipe > 0) bipe -= 256;
        sceAudioOutOutput(porta, bloco);
    }
    return NULL;
}

int hn_app_main(void) {
    hnPlatLog("teste da plataforma: inicio");
    int video = sceVideoOutOpen(0xFF, 0, 0, NULL);
    void* bufs[2];
    for (int i = 0; i < 2; i++) {
        off_t fis = 0;
        sceKernelAllocateDirectMemory(0, 0, 1920 * 1080 * 4, 2 << 20, 2, &fis);
        sceKernelMapDirectMemory(&bufs[i], 1920 * 1080 * 4, 0x33, 0, fis, 2 << 20);
    }
    OrbisVideoOutBufferAttribute attr;
    sceVideoOutSetBufferAttribute(&attr, 0x80000000, 1, 0, 1920, 1080, 1920);
    sceVideoOutRegisterBuffers(video, 0, bufs, 2, &attr);
    scePadInit();
    int pad = scePadOpen(1, 0, 0, NULL);
    sceAudioOutInit();
    pthread_t t; pthread_create(&t, NULL, somThread, NULL);
    // arquivo: escreve e lê pelo caminho do PS4 (tradução de caminhos)
    sceKernelMkdir("/data/HyperNeiva", 0777);
    FILE* f = fopen("/data/HyperNeiva/teste_plataforma.txt", "w");
    if (f) { fprintf(f, "ok\n"); fclose(f); }
    bool arquivoOk = (f != NULL);
    uint16_t texto[256] = { 'o', 'l', 'a', 0 }; bool tecladoAberto = false; int textoLen = 3;
    uint32_t antes = 0; int quadro = 0;
    for (;;) {
        OrbisPadData d; memset(&d, 0, sizeof(d));
        scePadReadState(pad, &d);
        uint32_t novo = d.buttons & ~antes; antes = d.buttons;
        if (novo & ORBIS_PAD_BUTTON_CROSS) bipe = 48000 / 5;
        if ((novo & ORBIS_PAD_BUTTON_TRIANGLE) && !tecladoAberto) {
            static uint16_t titulo[] = { 'D', 'i', 'g', 'i', 't', 'e', 0 };
            OrbisImeDialogSetting p; memset(&p, 0, sizeof(p));
            p.maxTextLength = 200; p.inputTextBuffer = (wchar_t*)texto; p.title = (const wchar_t*)titulo;
            tecladoAberto = sceImeDialogInit(&p, NULL) >= 0;
        }
        if (tecladoAberto && sceImeDialogGetStatus() == 2) {
            OrbisDialogResult r; sceImeDialogGetResult(&r); sceImeDialogTerm(); tecladoAberto = false;
            textoLen = 0; while (textoLen < 255 && texto[textoLen]) textoLen++;
            hnPlatLog("teclado: botao %d, %d letras", (int)r.endstatus, textoLen);
        }
        if (novo & ORBIS_PAD_BUTTON_CIRCLE) break;
        uint32_t* q = (uint32_t*)bufs[quadro & 1];
        ret(q, 0, 0, 1920, 1080, 0xFF101820);
        ret(q, (quadro * 8) % 1920, 0, 40, 30, 0xFF00AAFF);   // movimento: mostra o ritmo da tela
        const uint32_t bs[] = { ORBIS_PAD_BUTTON_UP, ORBIS_PAD_BUTTON_DOWN, ORBIS_PAD_BUTTON_LEFT, ORBIS_PAD_BUTTON_RIGHT, ORBIS_PAD_BUTTON_CROSS, ORBIS_PAD_BUTTON_CIRCLE,
                                ORBIS_PAD_BUTTON_SQUARE, ORBIS_PAD_BUTTON_TRIANGLE, ORBIS_PAD_BUTTON_L1, ORBIS_PAD_BUTTON_R1, ORBIS_PAD_BUTTON_L2, ORBIS_PAD_BUTTON_R2,
                                ORBIS_PAD_BUTTON_OPTIONS, ORBIS_PAD_BUTTON_L3, ORBIS_PAD_BUTTON_R3, ORBIS_PAD_BUTTON_TOUCH_PAD };
        for (int i = 0; i < 16; i++) ret(q, 100 + (i % 8) * 220, 120 + (i / 8) * 220, 180, 180, (d.buttons & bs[i]) ? 0xFF42D77D : 0xFF2A3644);
        ret(q, 100 + d.leftStick.x * 2, 620 + d.leftStick.y, 30, 30, 0xFFFFD166);
        ret(q, 900 + d.rightStick.x * 2, 620 + d.rightStick.y, 30, 30, 0xFFFF5555);
        ret(q, 1500, 620, 60, d.analogButtons.l2 + 1, 0xFF8E24AA); ret(q, 1600, 620, 60, d.analogButtons.r2 + 1, 0xFF8E24AA);
        ret(q, 100, 950, 60, 60, arquivoOk ? 0xFF42D77D : 0xFFFF5555);                 // arquivo gravado
        for (int i = 0; i < textoLen && i < 40; i++) ret(q, 200 + i * 30, 950, 24, 60, 0xFFFFFFFF);   // letras do teclado
        sceVideoOutSubmitFlip(video, quadro & 1, 1, 0);
        quadro++;
    }
    hnPlatLog("teste da plataforma: fim");
    return 0;
}
