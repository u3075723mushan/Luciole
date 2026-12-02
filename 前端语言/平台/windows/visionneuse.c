/* visionneuse.c — visionneuse de page .lucp sous Windows (non testée) */

#include "fenetre_win32.h"
#include "page_dessin.h"
#include "page_disposition.h"
#include "page_runtime.h"
#include "rendu_gdi.h"

#include <stdio.h>
#include <stdlib.h>

static PageRenduGdi *g_rendu;
static PageRuntime *g_runtime;
static FenetreWin *g_fenetre;
static HWND g_hwnd;

static void redessiner(void)
{
    PageListeDessin liste;
    int l = fenetre_win_largeur(g_fenetre);
    int h = fenetre_win_hauteur(g_fenetre);

    if (g_rendu == NULL || l <= 0 || h <= 0) {
        return;
    }
    if (l != g_rendu->largeur || h != g_rendu->hauteur) {
        page_gdi_liberer(g_rendu);
        g_rendu = page_gdi_creer(l, h, 1);
        if (g_rendu == NULL) {
            return;
        }
    }
    page_runtime_definir_taille(g_runtime, l, h);
    page_disposer_arbre(g_runtime, page_gdi_backend(g_rendu));
    page_liste_dessin_init(&liste);
    page_peindre_arbre(g_runtime, &liste, page_gdi_backend(g_rendu));
    page_gdi_executer(g_rendu, &liste, 0, 0, l, h);
    page_gdi_presenter(g_rendu, g_hwnd);
    page_liste_dessin_liberer(&liste);
}

static void sur_evenement(PageEvenement *evenement, void *contexte)
{
    (void)contexte;
    if (g_runtime != NULL) {
        page_runtime_evenement(g_runtime, evenement);
        redessiner();
    }
}

static void sur_tick(void *contexte)
{
    (void)contexte;
    if (g_runtime != NULL) {
        page_runtime_avancer(g_runtime, 16);
        redessiner();
    }
}

int main(int argc, char **argv)
{
    FenetreWinCallbacks callbacks;
    FenetreWin *fenetre;

    if (argc < 2) {
        fprintf(stderr, "usage : visionneuse page.lucp\n");
        return 2;
    }
    g_runtime = page_runtime_creer(NULL);
    if (!page_runtime_charger_fichier(g_runtime, argv[1])) {
        fprintf(stderr, "Erreur : %s\n", page_runtime_message_erreur(g_runtime));
        return 1;
    }
    callbacks.evenement = sur_evenement;
    callbacks.tick = sur_tick;
    callbacks.contexte = NULL;
    fenetre = fenetre_win_creer("Luciole", 1100, 760, callbacks);
    if (fenetre == NULL) {
        return 1;
    }
    g_fenetre = fenetre;
    g_hwnd = fenetre_win_hwnd(fenetre);
    g_rendu = page_gdi_creer(1100, 760, 1);
    redessiner();
    fenetre_win_boucle(fenetre);
    page_gdi_liberer(g_rendu);
    page_runtime_liberer(g_runtime);
    fenetre_win_liberer(fenetre);
    return 0;
}
