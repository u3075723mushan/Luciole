/* rendu_gdi.c — backend GDI minimal (Windows, non testé) */

#include "rendu_gdi.h"
#include "page_util.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include <windows.h>

static HDC g_contexte;
static HFONT g_police;

static WCHAR *utf16(const char *texte, size_t longueur)
{
    int taille = MultiByteToWideChar(CP_UTF8, 0, texte, (int)longueur, NULL, 0);
    WCHAR *sortie = malloc(((size_t)taille + 1) * sizeof *sortie);

    if (sortie == NULL) {
        return NULL;
    }
    MultiByteToWideChar(CP_UTF8, 0, texte, (int)longueur, sortie, taille);
    sortie[taille] = 0;
    return sortie;
}

static HFONT police_pour(const char *nom, double taille, bool gras, bool italique)
{
    WCHAR *famille = utf16(nom != NULL ? nom : "Segoe UI", strlen(nom != NULL ? nom : "Segoe UI"));
    HFONT fonte = CreateFontW(
        -(int)(taille + 0.5), 0, 0, 0, gras ? FW_BOLD : FW_NORMAL,
        italique ? TRUE : FALSE, FALSE, FALSE, DEFAULT_CHARSET,
        OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
        DEFAULT_PITCH | FF_DONTCARE, famille != NULL ? famille : L"Segoe UI");

    free(famille);
    return fonte;
}

static double mesurer(void *contexte, const char *texte, size_t longueur,
                      const char *police, double taille, bool gras, bool italique)
{
    HDC dc = (HDC)contexte;
    HFONT fonte = police_pour(police, taille, gras, italique);
    HFONT ancienne = SelectObject(dc, fonte);
    WCHAR *t = utf16(texte, longueur);
    SIZE taille_texte = {0, 0};

    if (t != NULL) {
        GetTextExtentPoint32W(dc, t, (int)wcslen(t), &taille_texte);
        free(t);
    }
    SelectObject(dc, ancienne);
    DeleteObject(fonte);
    return (double)taille_texte.cx;
}

static double hauteur(void *contexte, const char *police, double taille,
                      bool gras, bool italique)
{
    HDC dc = (HDC)contexte;
    HFONT fonte = police_pour(police, taille, gras, italique);
    HFONT ancienne = SelectObject(dc, fonte);
    TEXTMETRICW mesures;
    double h = taille * 1.3;

    if (GetTextMetricsW(dc, &mesures)) {
        h = (double)(mesures.tmHeight + mesures.tmExternalLeading);
    }
    SelectObject(dc, ancienne);
    DeleteObject(fonte);
    return h;
}

PageRenduGdi *page_gdi_creer(int largeur, int hauteur_px, double echelle)
{
    PageRenduGdi *rendu = calloc(1, sizeof *rendu);
    BITMAPINFO info;
    HDC ecran;

    if (rendu == NULL) {
        return NULL;
    }
    rendu->largeur = largeur;
    rendu->hauteur = hauteur_px;
    rendu->echelle = echelle > 0 ? echelle : 1;
    ecran = GetDC(NULL);
    rendu->memoire = CreateCompatibleDC(ecran);
    ReleaseDC(NULL, ecran);
    memset(&info, 0, sizeof info);
    info.bmiHeader.biSize = sizeof info.bmiHeader;
    info.bmiHeader.biWidth = (LONG)(largeur * rendu->echelle);
    info.bmiHeader.biHeight = -(LONG)(hauteur_px * rendu->echelle);
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;
    rendu->bitmap = CreateDIBSection(rendu->memoire, &info, DIB_RGB_COLORS,
                                     &rendu->pixels, NULL, 0);
    SelectObject(rendu->memoire, rendu->bitmap);
    SetBkMode(rendu->memoire, TRANSPARENT);
    SetGraphicsMode(rendu->memoire, GM_ADVANCED);
    rendu->backend.contexte = rendu->memoire;
    rendu->backend.largeur_texte = mesurer;
    rendu->backend.hauteur_ligne = hauteur;
    return rendu;
}

void page_gdi_liberer(PageRenduGdi *rendu)
{
    if (rendu == NULL) {
        return;
    }
    if (rendu->bitmap != NULL) DeleteObject(rendu->bitmap);
    if (rendu->memoire != NULL) DeleteDC(rendu->memoire);
    free(rendu);
}

const PageBackend *page_gdi_backend(PageRenduGdi *rendu)
{
    return &rendu->backend;
}

static COLORREF couleur(PageCouleur c)
{
    return RGB((int)(c.r * 255), (int)(c.g * 255), (int)(c.b * 255));
}

static void rectangle(PageRenduGdi *rendu, const PageCommande *c)
{
    HBRUSH brosse = CreateSolidBrush(couleur(c->couleur));
    HPEN stylo = c->bord > 0 ? CreatePen(PS_SOLID, (int)c->bord, couleur(c->couleur))
                             : (HPEN)GetStockObject(NULL_PEN);
    HGDIOBJ ancienne_b = SelectObject(rendu->memoire, brosse);
    HGDIOBJ ancienne_s = SelectObject(rendu->memoire, stylo);

    if (c->rayon > 0) {
        RoundRect(rendu->memoire, (int)(c->x * rendu->echelle),
                  (int)(c->y * rendu->echelle),
                  (int)((c->x + c->largeur) * rendu->echelle),
                  (int)((c->y + c->hauteur) * rendu->echelle),
                  (int)(c->rayon * 2 * rendu->echelle),
                  (int)(c->rayon * 2 * rendu->echelle));
    } else {
        Rectangle(rendu->memoire, (int)(c->x * rendu->echelle),
                  (int)(c->y * rendu->echelle),
                  (int)((c->x + c->largeur) * rendu->echelle),
                  (int)((c->y + c->hauteur) * rendu->echelle));
    }
    SelectObject(rendu->memoire, ancienne_b);
    SelectObject(rendu->memoire, ancienne_s);
    DeleteObject(brosse);
    if (c->bord > 0) DeleteObject(stylo);
}

static void cercle(PageRenduGdi *rendu, const PageCommande *c)
{
    HBRUSH brosse = CreateSolidBrush(couleur(c->couleur));
    HPEN stylo = CreatePen(PS_SOLID, 1, couleur(c->couleur));
    HGDIOBJ ancienne_b = SelectObject(rendu->memoire, brosse);
    HGDIOBJ ancienne_s = SelectObject(rendu->memoire, stylo);

    Ellipse(rendu->memoire, (int)(c->x * rendu->echelle),
            (int)(c->y * rendu->echelle),
            (int)((c->x + c->largeur) * rendu->echelle),
            (int)((c->y + c->hauteur) * rendu->echelle));
    SelectObject(rendu->memoire, ancienne_b);
    SelectObject(rendu->memoire, ancienne_s);
    DeleteObject(brosse);
    DeleteObject(stilo);
}

static void texte_gdi(PageRenduGdi *rendu, const PageCommande *c)
{
    HFONT fonte = police_pour(c->police, c->taille, c->gras, c->italique);
    HFONT ancienne = SelectObject(rendu->memoire, fonte);
    WCHAR *t = utf16(c->texte, strlen(c->texte));
    SIZE mesure = {0, 0};
    int x = (int)(c->x * rendu->echelle);
    int y = (int)(c->y * rendu->echelle);

    if (t != NULL) {
        GetTextExtentPoint32W(rendu->memoire, t, (int)wcslen(t), &mesure);
        if (c->alignement == PAGE_TEXTE_CENTRE) {
            x += (int)((c->largeur * rendu->echelle - mesure.cx) / 2);
        } else if (c->alignement == PAGE_TEXTE_DROITE) {
            x += (int)(c->largeur * rendu->echelle - mesure.cx);
        }
        SetTextColor(rendu->memoire, couleur(c->couleur));
        TextOutW(rendu->memoire, x, y, t, (int)wcslen(t));
        free(t);
    }
    SelectObject(rendu->memoire, ancienne);
    DeleteObject(fonte);
}

void page_gdi_executer(PageRenduGdi *rendu, const PageListeDessin *liste,
                       double sale_x, double sale_y, double sale_l,
                       double sale_h)
{
    for (size_t i = 0; i < liste->nombre; i++) {
        const PageCommande *c = &liste->commandes[i];

        switch (c->type) {
        case PAGE_DESSIN_RECT:
        case PAGE_DESSIN_RECT_ARRONDI:
            rectangle(rendu, c);
            break;
        case PAGE_DESSIN_CERCLE:
            cercle(rendu, c);
            break;
        case PAGE_DESSIN_TEXTE:
            texte_gdi(rendu, c);
            break;
        case PAGE_DESSIN_LIGNE:
        case PAGE_DESSIN_CHEMIN: {
            POINT points[256];
            size_t n = c->nombre_points < 256 ? c->nombre_points : 256;
            HPEN stylo = CreatePen(PS_SOLID, (int)(c->bord > 0 ? c->bord : 1),
                                   couleur(c->couleur));
            HGDIOBJ ancien = SelectObject(rendu->memoire, stylo);

            for (size_t k = 0; k < n; k++) {
                points[k].x = (LONG)(c->points[k].x * rendu->echelle);
                points[k].y = (LONG)(c->points[k].y * rendu->echelle);
            }
            Polyline(rendu->memoire, points, (int)n);
            SelectObject(rendu->memoire, ancien);
            DeleteObject(stilo);
            break;
        }
        default:
            break;
        }
    }
    (void)g_contexte;
    (void)g_police;
    (void)sale_x;
    (void)sale_y;
    (void)sale_l;
    (void)sale_h;
}

void page_gdi_presenter(PageRenduGdi *rendu, HWND fenetre)
{
    HDC ecran = GetDC(fenetre);
    RECT cadre;

    GetClientRect(fenetre, &cadre);
    SetStretchBltMode(ecran, HALFTONE);
    StretchBlt(ecran, 0, 0, cadre.right, cadre.bottom, rendu->memoire, 0, 0,
               (int)(rendu->largeur * rendu->echelle),
               (int)(rendu->hauteur * rendu->echelle), SRCCOPY);
    ReleaseDC(fenetre, ecran);
}
