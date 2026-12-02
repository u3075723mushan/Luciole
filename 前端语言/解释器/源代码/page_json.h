/* page_json.h —— analyse et sérialisation JSON natives pour Luciole. */

#ifndef LUCIOLE_PAGE_JSON_H
#define LUCIOLE_PAGE_JSON_H

#include "luciole.h"

/* Analyse un texte JSON. En cas d’erreur, renvoie une valeur « rien » et
 * remplit *erreur avec un message alloué (à libérer). */
Valeur page_json_analyser(const char *texte, size_t longueur, char **erreur);

/* Sérialise une valeur Luciole en JSON (alloué). */
char *page_json_serialiser(const Valeur *valeur);

#endif /* LUCIOLE_PAGE_JSON_H */
