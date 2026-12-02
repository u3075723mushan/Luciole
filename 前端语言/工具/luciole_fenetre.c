/* luciole_fenetre.c —— affiche une page .lucp dans une fenêtre native */

#include "fenetre.h"
#include "page_dessin.h"
#include "page_disposition.h"
#include "page_runtime.h"
#include "rendu_cg.h"

#include <CoreFoundation/CoreFoundation.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    PageRuntime *runtime;
    FenetreMac *fenetre;
    PageRenduCg *rendu;
    PageListeDessin liste;
    bool a_rendre;
} Application;

static void redessiner(Application *app)
{
    double largeur = fenetre_largeur_points(app->fenetre);
    double hauteur = fenetre_hauteur_points(app->fenetre);
    void *image;

    if (app->rendu != NULL) {
        page_cg_liberer(app->rendu);
        app->rendu = NULL;
    }
    app->rendu = page_cg_creer(largeur, hauteur, fenetre_echelle(app->fenetre));
    if (app->rendu == NULL) {
        return;
    }
    page_runtime_definir_taille(app->runtime, largeur, hauteur);
    page_disposer_arbre(app->runtime, page_cg_backend(app->rendu));
    page_liste_dessin_liberer(&app->liste);
    page_liste_dessin_init(&app->liste);
    page_peindre_arbre(app->runtime, &app->liste, page_cg_backend(app->rendu));
    page_cg_executer(app->rendu, &app->liste, 0, 0, largeur, hauteur);
    image = page_cg_image(app->rendu);
    if (image != NULL) {
        fenetre_definir_image(app->fenetre, image);
        CFRelease(image);
    }
}

static void sur_evenement(PageEvenement *evenement, void *contexte)
{
    Application *app = contexte;

    if (page_runtime_evenement(app->runtime, evenement)) {
        if (page_runtime_message_erreur(app->runtime) != NULL) {
            fprintf(stderr, "Erreur : %s\n",
                    page_runtime_message_erreur(app->runtime));
        }
        redessiner(app);
    }
}

static void sur_tick(void *contexte)
{
    Application *app = contexte;

    redessiner(app);
}

int main(int argc, char **argv)
{
    Application app;
    FenetreCallbacks callbacks;
    PageHote hote;

    if (argc < 2) {
        fprintf(stderr, "usage : %s page.lucp\n", argv[0]);
        return 2;
    }
    memset(&app, 0, sizeof app);
    memset(&hote, 0, sizeof hote);
    app.runtime = page_runtime_creer(&hote);
    if (!page_runtime_charger_fichier(app.runtime, argv[1])) {
        fprintf(stderr, "Erreur : %s\n", page_runtime_message_erreur(app.runtime));
        return 1;
    }
    page_liste_dessin_init(&app.liste);
    callbacks.evenement = sur_evenement;
    callbacks.tick = sur_tick;
    callbacks.contexte = &app;
    app.fenetre = fenetre_creer(page_runtime_titre(app.runtime), 1100, 760,
                                callbacks);
    if (app.fenetre == NULL) {
        fprintf(stderr, "Impossible de créer la fenêtre.\n");
        return 1;
    }
    redessiner(&app);
    fenetre_boucle(app.fenetre);
    fenetre_liberer(app.fenetre);
    page_liste_dessin_liberer(&app.liste);
    page_cg_liberer(app.rendu);
    page_runtime_liberer(app.runtime);
    return 0;
}
