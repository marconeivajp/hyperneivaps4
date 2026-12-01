// Incluído à força só no main.cpp (build_apk.ps1). Com -Dmain=hn_app_main, o main do app vira
// hn_app_main; esta declaração antes dele dá ligação C ao nome, para o plat_android.c (em C) chamar.
#pragma once
#ifdef __cplusplus
extern "C"
#endif
int hn_app_main(void);
