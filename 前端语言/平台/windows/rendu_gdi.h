/* rendu_gdi.h — rendu GDI du moteur Luciole (Windows, non testé) */

#ifndef LUCIOLE_RENDU_GDI_H
#define LUCIOLE_RENDU_GDI_H

#include "page_dessin.h"
#include "page_natif.h"

#include <windows.h>

typedef struct {
    int largeur;
    int hauteur;
    double echelle;
    HDC memoire;
    HBITMAP bitmap;
    void *pixels;
    PageBackend backend;
} PageRenduGdi;

PageRenduGdi *page_gdi_creer(int largeur, int hauteur, double echelle);
void page_gdi_liberer(PageRenduGdi *rendu);
const PageBackend *page_gdi_backend(PageRenduGdi *rendu);
void page_gdi_executer(PageRenduGdi *rendu, const PageListeDessin *liste,
                       double sale_x, double sale_y, double sale_l,
                       double sale_h);
void page_gdi_presenter(PageRenduGdi *rendu, HWND fenetre);

#endif
