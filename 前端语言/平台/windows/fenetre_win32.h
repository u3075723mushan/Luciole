/* fenetre_win32.h — fenêtre Win32 (Windows, non testé) */

#ifndef LUCIOLE_FENETRE_WIN32_H
#define LUCIOLE_FENETRE_WIN32_H

#include "page_runtime.h"
#include <windows.h>

typedef struct FenetreWin FenetreWin;

typedef struct {
    void (*evenement)(PageEvenement *evenement, void *contexte);
    void (*tick)(void *contexte);
    void *contexte;
} FenetreWinCallbacks;

FenetreWin *fenetre_win_creer(const char *titre, int largeur, int hauteur,
                              FenetreWinCallbacks callbacks);
void fenetre_win_liberer(FenetreWin *fenetre);
void fenetre_win_presenter(FenetreWin *fenetre, void *pixels, int largeur,
                           int hauteur, double echelle);
void fenetre_win_boucle(FenetreWin *fenetre);
int fenetre_win_largeur(FenetreWin *fenetre);
int fenetre_win_hauteur(FenetreWin *fenetre);
bool fenetre_win_fermee(FenetreWin *fenetre);
HWND fenetre_win_hwnd(FenetreWin *fenetre);

#endif
