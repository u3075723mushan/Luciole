/* ============================================================
 * page_grammaire.h —— vocabulaire du langage d’interface
 *
 * Les mots de l’interface sont des identifiants contextuels : le lexeur
 * Luciole n’est pas modifié, un programme .luc peut donc continuer
 * d’utiliser « page » ou « colonne » comme nom de variable.
 * ============================================================ */

#ifndef LUCIOLE_PAGE_GRAMMAIRE_H
#define LUCIOLE_PAGE_GRAMMAIRE_H

#include <stdbool.h>
#include <stddef.h>

typedef enum {
    PAGE_ELEMENT_CONTENEUR,
    PAGE_ELEMENT_FEUILLE,
    PAGE_ELEMENT_INCONNU
} PageGenreElement;

/* Élément : nom, genre, catégorie de composant natif. */
PageGenreElement page_grammaire_element(const char *type);

/* Attributs génériques (mise en page, style, accessibilité). */
bool page_grammaire_attribut(const char *nom);

/* Attributs propres à un composant (placeholder, options, lié…). */
bool page_grammaire_attribut_composant(const char *nom);

/* Événements : au_clic, au_saisir, au_changement, au_survol… */
bool page_grammaire_evenement(const char *nom);

/* États de style : survol, focus, actif, desactive, selectionne. */
bool page_grammaire_etat_style(const char *nom);

/* Noms d’éléments connus, pour les diagnostics. */
size_t page_grammaire_nombre_elements(void);
const char *page_grammaire_element_a(size_t index);

size_t page_grammaire_nombre_attributs(void);
const char *page_grammaire_attribut_a(size_t index);

#endif /* LUCIOLE_PAGE_GRAMMAIRE_H */
