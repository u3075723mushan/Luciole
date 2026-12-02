/* ============================================================
 * page_disposition.h —— moteur de mise en page Luciole
 * ============================================================ */

#ifndef LUCIOLE_PAGE_DISPOSITION_H
#define LUCIOLE_PAGE_DISPOSITION_H

#include "page_natif.h"
#include "page_runtime.h"

/* Dispose l’arbre complet dans la fenêtre. Les nœuds dont la géométrie
 * n’a pas changé conservent leur cache lorsque c’est possible. */
void page_disposer_arbre(PageRuntime *rt, const PageBackend *backend);

/* Mesure intrinsèque d’un nœud (utile aux tests et aux composants). */
void page_mesurer_noeud(PageNoeud *noeud, double largeur_disponible,
                        double *largeur, double *hauteur,
                        const PageBackend *backend);

#endif /* LUCIOLE_PAGE_DISPOSITION_H */
