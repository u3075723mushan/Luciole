/* rendu_cg.h —— rendu CoreGraphics du moteur Luciole (macOS) */

#ifndef LUCIOLE_RENDU_CG_H
#define LUCIOLE_RENDU_CG_H

#include "page_dessin.h"
#include "page_natif.h"

typedef struct PageRenduCg PageRenduCg;

PageRenduCg *page_cg_creer(double largeur, double hauteur, double echelle);
void page_cg_liberer(PageRenduCg *rendu);

const PageBackend *page_cg_backend(PageRenduCg *rendu);

/* Exécute une liste de commandes, éventuellement limitée à un rectangle
 * sale (coordonnées en points). */
void page_cg_executer(PageRenduCg *rendu, const PageListeDessin *liste,
                      double sale_x, double sale_y, double sale_largeur,
                      double sale_hauteur);

bool page_cg_ecrire_png(PageRenduCg *rendu, const char *chemin);

/* Exécute une liste avec un décalage (barre d’outils du navigateur). */
void page_cg_executer_decale(PageRenduCg *rendu, const PageListeDessin *liste,
                             double dx, double dy, double sale_x,
                             double sale_y, double sale_largeur,
                             double sale_hauteur);

/* Accès bas niveau (fenêtre native). */
void *page_cg_contexte(PageRenduCg *rendu);
void *page_cg_image(PageRenduCg *rendu);
double page_cg_echelle(PageRenduCg *rendu);

#endif /* LUCIOLE_RENDU_CG_H */
