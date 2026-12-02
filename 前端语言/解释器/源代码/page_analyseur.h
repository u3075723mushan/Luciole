/* ============================================================
 * page_analyseur.h —— analyseur syntaxique du langage .lucp
 * ============================================================ */

#ifndef LUCIOLE_PAGE_ANALYSEUR_H
#define LUCIOLE_PAGE_ANALYSEUR_H

#include "page_arbre.h"

/* Analyse une source complète. En cas d’échec, renvoie NULL et laisse
 * le diagnostic dans le système d’erreurs de Luciole. */
PageDocument *page_analyser_source(const char *source, const char *fichier);

#endif /* LUCIOLE_PAGE_ANALYSEUR_H */
