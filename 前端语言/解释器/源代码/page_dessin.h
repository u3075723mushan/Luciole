/* ============================================================
 * page_dessin.h —— liste de commandes de dessin Luciole
 *
 * Le moteur produit ces commandes ; la couche native les exécute avec
 * une API graphique de bas niveau. Aucune commande n’est du HTML, du
 * CSS ou du JavaScript.
 * ============================================================ */

#ifndef LUCIOLE_PAGE_DESSIN_H
#define LUCIOLE_PAGE_DESSIN_H

#include "page_natif.h"
#include "page_runtime.h"
#include "page_style.h"

typedef struct {
    double x, y;
} PagePoint;

typedef enum {
    PAGE_DESSIN_RECT,
    PAGE_DESSIN_RECT_ARRONDI,
    PAGE_DESSIN_CERCLE,
    PAGE_DESSIN_LIGNE,
    PAGE_DESSIN_CHEMIN,
    PAGE_DESSIN_TEXTE,
    PAGE_DESSIN_DEGRADE,
    PAGE_DESSIN_IMAGE,
    PAGE_DESSIN_CLIP,
    PAGE_DESSIN_FIN_CLIP,
    PAGE_DESSIN_OPACITE,
    PAGE_DESSIN_FIN_OPACITE
} PageTypeDessin;

typedef enum {
    PAGE_TEXTE_GAUCHE,
    PAGE_TEXTE_CENTRE,
    PAGE_TEXTE_DROITE
} PageAlignementTexte;

typedef struct {
    PageTypeDessin type;
    double x, y, largeur, hauteur;
    double rayon;
    double bord;
    double opacite;
    double angle;
    PageCouleur couleur;
    PageCouleur couleur2;
    bool a_couleur2;
    bool remplir;
    char *texte;
    char *police;
    double taille;
    bool gras;
    bool italique;
    bool souligne;
    PageAlignementTexte alignement;
    double interligne;
    PagePoint *points;
    size_t nombre_points;
    char *chemin_image;
    /* pour la lisibilité des captures et du débogage */
    const char *origine;
} PageCommande;

typedef struct {
    PageCommande *commandes;
    size_t nombre;
    size_t capacite;
} PageListeDessin;

void page_liste_dessin_init(PageListeDessin *liste);
void page_liste_dessin_liberer(PageListeDessin *liste);
PageCommande *page_liste_dessin_ajouter(PageListeDessin *liste,
                                        PageTypeDessin type);

/* Construit la liste de commandes pour l’arbre disposé. */
void page_peindre_arbre(PageRuntime *rt, PageListeDessin *liste,
                        const PageBackend *backend);

#endif /* LUCIOLE_PAGE_DESSIN_H */
