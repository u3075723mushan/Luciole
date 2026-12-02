/* ============================================================
 * json.h —— analyse et sérialisation JSON natives
 *
 * Convention JSON compacte : UTF-8 brut (pas d’échappement ASCII),
 * séparateurs compacts, entiers sans point.
 * ============================================================ */

#ifndef LUCIOLE_JSON_H
#define LUCIOLE_JSON_H

#include "luciole.h"

#include <stdbool.h>
#include <stddef.h>

/* Détail d’une erreur d’analyse. Les messages et les positions sont
 * exprimés en caractères, avec une ligne et une colonne. */
typedef struct {
    char message[96];
    size_t position;   /* nombre de caractères avant l’erreur */
    int ligne;
    int colonne;
} JsonErreur;

/* Analyse un texte JSON. En cas d’échec, renvoie « rien » et remplit
 * *erreur (si non NULL). */
Valeur json_analyser_texte(const char *texte, size_t longueur,
                           JsonErreur *erreur);

/* Sérialise une valeur Luciole ; renvoie une chaîne allouée (à libérer).
 * En mode strict, une fonction rend la conversion impossible : *echec
 * passe à vrai et *type_echec reçoit le nom du type fautif. En mode
 * permissif, la fonction est écrite comme son texte affichable, ce que
 * fait « json_générer ». */
char *json_serialiser_valeur(const Valeur *valeur, bool strict, bool *echec,
                             const char **type_echec);

#endif /* LUCIOLE_JSON_H */
