/* ============================================================
 * page_natif.h —— interface entre le moteur et la couche native
 *
 * La mesure du texte dépend de la police du système : elle est fournie
 * par la plateforme (CoreText sur macOS, GDI sur Windows). Le calcul de
 * la mise en page, lui, reste entièrement dans le moteur Luciole.
 * ============================================================ */

#ifndef LUCIOLE_PAGE_NATIF_H
#define LUCIOLE_PAGE_NATIF_H

#include <stdbool.h>
#include <stddef.h>

typedef struct {
    void *contexte;

    /* Largeur d’une chaîne UTF-8 dans une police donnée. */
    double (*largeur_texte)(void *contexte, const char *texte, size_t longueur,
                            const char *police, double taille, bool gras,
                            bool italique);

    /* Hauteur de ligne (ascendante + descendante) pour une police. */
    double (*hauteur_ligne)(void *contexte, const char *police, double taille,
                            bool gras, bool italique);
} PageBackend;

#endif /* LUCIOLE_PAGE_NATIF_H */
