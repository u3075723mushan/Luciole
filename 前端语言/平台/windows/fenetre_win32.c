/* fenetre_win32.c — fenêtre Win32 minimale (non testée) */

#include "fenetre_win32.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

struct FenetreWin {
    HWND hwnd;
    FenetreWinCallbacks callbacks;
    bool fermee;
    int largeur;
    int hauteur;
    void *pixels;
    int pixels_largeur;
    int pixels_hauteur;
    double echelle;
};

static FenetreWin *g_fenetre;

static void envoyer_evenement(PageEvenement *e)
{
    if (g_fenetre != NULL && g_fenetre->callbacks.evenement != NULL) {
        g_fenetre->callbacks.evenement(e, g_fenetre->callbacks.contexte);
    }
}

static LRESULT CALLBACK procedure(HWND hwnd, UINT message, WPARAM wparam,
                                  LPARAM lparam)
{
    FenetreWin *f = (FenetreWin *)GetWindowLongPtrW(hwnd, GWLP_USERDATA);

    switch (message) {
    case WM_CREATE:
        return 0;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(hwnd, &ps);

        if (f != NULL && f->pixels != NULL) {
            BITMAPINFO info;
            memset(&info, 0, sizeof info);
            info.bmiHeader.biSize = sizeof info.bmiHeader;
            info.bmiHeader.biWidth = f->pixels_largeur;
            info.bmiHeader.biHeight = -f->pixels_hauteur;
            info.bmiHeader.biPlanes = 1;
            info.bmiHeader.biBitCount = 32;
            info.bmiHeader.biCompression = BI_RGB;
            SetStretchBltMode(dc, HALFTONE);
            StretchDIBits(dc, 0, 0, f->largeur, f->hauteur, 0, 0,
                          f->pixels_largeur, f->pixels_hauteur, f->pixels,
                          &info, DIB_RGB_COLORS, SRCCOPY);
        }
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_SIZE:
        if (f != NULL) {
            f->largeur = LOWORD(lparam);
            f->hauteur = HIWORD(lparam);
            if (f->callbacks.tick != NULL) {
                f->callbacks.tick(f->callbacks.contexte);
            }
        }
        return 0;
    case WM_MOUSEMOVE: {
        PageEvenement e;
        memset(&e, 0, sizeof e);
        e.type = PAGE_EV_MOUSE_MOVE;
        e.x = (double)LOWORD(lparam);
        e.y = (double)HIWORD(lparam);
        envoyer_evenement(&e);
        return 0;
    }
    case WM_LBUTTONDOWN:
    case WM_LBUTTONUP: {
        PageEvenement e;
        memset(&e, 0, sizeof e);
        e.type = message == WM_LBUTTONDOWN ? PAGE_EV_MOUSE_DOWN : PAGE_EV_MOUSE_UP;
        e.x = (double)LOWORD(lparam);
        e.y = (double)HIWORD(lparam);
        e.bouton = 0;
        envoyer_evenement(&e);
        return 0;
    }
    case WM_MOUSEWHEEL: {
        PageEvenement e;
        memset(&e, 0, sizeof e);
        e.type = PAGE_EV_MOELLETTE;
        e.delta_y = -(double)GET_WHEEL_DELTA_WPARAM(wparam) / 120.0 * 40.0;
        envoyer_evenement(&e);
        return 0;
    }
    case WM_CHAR: {
        PageEvenement e;
        char utf8[8];
        int n = WideCharToMultiByte(CP_UTF8, 0, (LPCWSTR)&wparam, 1, utf8,
                                    sizeof utf8, NULL, NULL);
        if (n > 0) {
            utf8[n] = '\0';
            memset(&e, 0, sizeof e);
            e.type = PAGE_EV_TEXTE;
            e.texte = utf8;
            envoyer_evenement(&e);
        }
        return 0;
    }
    case WM_KEYDOWN: {
        PageEvenement e;
        memset(&e, 0, sizeof e);
        e.type = PAGE_EV_TOUCHE;
        e.touche = (uint32_t)wparam;
        if (GetKeyState(VK_SHIFT) & 0x8000) e.touches |= 1;
        if (GetKeyState(VK_CONTROL) & 0x8000) e.touches |= 2;
        envoyer_evenement(&e);
        return 0;
    }
    case WM_TIMER:
        if (f != NULL && f->callbacks.tick != NULL) {
            f->callbacks.tick(f->callbacks.contexte);
        }
        return 0;
    case WM_DESTROY:
        if (f != NULL) f->fermee = true;
        PostQuitMessage(0);
        return 0;
    default:
        return DefWindowProcW(hwnd, message, wparam, lparam);
    }
}

FenetreWin *fenetre_win_creer(const char *titre, int largeur, int hauteur,
                              FenetreWinCallbacks callbacks)
{
    FenetreWin *f = calloc(1, sizeof *f);
    WNDCLASSW classe;
    WCHAR *titre_w;
    int taille;

    if (f == NULL) {
        return NULL;
    }
    f->callbacks = callbacks;
    f->largeur = largeur;
    f->hauteur = hauteur;
    f->echelle = 1;
    g_fenetre = f;
    memset(&classe, 0, sizeof classe);
    classe.lpfnWndProc = procedure;
    classe.hInstance = GetModuleHandleW(NULL);
    classe.lpszClassName = L"LucioleFenetre";
    classe.hCursor = LoadCursor(NULL, IDC_ARROW);
    classe.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    RegisterClassW(&classe);
    taille = MultiByteToWideChar(CP_UTF8, 0, titre != NULL ? titre : "Luciole",
                                 -1, NULL, 0);
    titre_w = malloc((size_t)taille * sizeof *titre_w);
    if (titre_w != NULL) {
        MultiByteToWideChar(CP_UTF8, 0, titre != NULL ? titre : "Luciole", -1,
                            titre_w, taille);
    }
    f->hwnd = CreateWindowExW(0, L"LucioleFenetre",
                              titre_w != NULL ? titre_w : L"Luciole",
                              WS_OVERLAPPEDWINDOW | WS_VISIBLE, CW_USEDEFAULT,
                              CW_USEDEFAULT, largeur, hauteur, NULL, NULL,
                              classe.hInstance, NULL);
    free(titre_w);
    if (f->hwnd == NULL) {
        free(f);
        return NULL;
    }
    SetWindowLongPtrW(f->hwnd, GWLP_USERDATA, (LONG_PTR)f);
    SetTimer(f->hwnd, 1, 16, NULL);
    return f;
}

void fenetre_win_presenter(FenetreWin *fenetre, void *pixels, int largeur,
                           int hauteur, double echelle)
{
    if (fenetre == NULL) {
        return;
    }
    fenetre->pixels = pixels;
    fenetre->pixels_largeur = largeur;
    fenetre->pixels_hauteur = hauteur;
    fenetre->echelle = echelle;
    InvalidateRect(fenetre->hwnd, NULL, FALSE);
    UpdateWindow(fenetre->hwnd);
}

void fenetre_win_boucle(FenetreWin *fenetre)
{
    MSG message;

    while (fenetre != NULL && !fenetre->fermee) {
        while (PeekMessageW(&message, NULL, 0, 0, PM_REMOVE)) {
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
        Sleep(1);
    }
}

int fenetre_win_largeur(FenetreWin *fenetre)
{
    return fenetre != NULL ? fenetre->largeur : 0;
}

int fenetre_win_hauteur(FenetreWin *fenetre)
{
    return fenetre != NULL ? fenetre->hauteur : 0;
}

bool fenetre_win_fermee(FenetreWin *fenetre)
{
    return fenetre == NULL || fenetre->fermee;
}

HWND fenetre_win_hwnd(FenetreWin *fenetre)
{
    return fenetre != NULL ? fenetre->hwnd : NULL;
}

void fenetre_win_liberer(FenetreWin *fenetre)
{
    if (fenetre != NULL) {
        if (fenetre->hwnd != NULL) DestroyWindow(fenetre->hwnd);
        free(fenetre);
    }
}
