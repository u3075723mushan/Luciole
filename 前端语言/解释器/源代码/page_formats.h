/* ============================================================
 * page_formats.h —— analyse des formats simplifiés .lui et .page
 *
 * Trois sources peuvent être chargées par le moteur :
 *
 *   .lucp  langage d’interface complet (page_analyseur.c)
 *   .lui   document de nœuds, une ligne par nœud
 *   .page  langage de page simplifié, même grammaire que le
 *          rendu .lui mais écrite avec des blocs « fin »
 *
 * Aucun de ces formats ne produit de HTML, de CSS ou de JavaScript :
 * ils décrivent tous le même arbre de nœuds natifs.
 * ============================================================ */

#ifndef LUCIOLE_PAGE_FORMATS_H
#define LUCIOLE_PAGE_FORMATS_H

#include "page_arbre.h"

typedef enum {
    PAGE_FORMAT_LUCP,
    PAGE_FORMAT_LUI,
    PAGE_FORMAT_PAGE
} PageFormat;

/* Devine le format d’une source sans l’analyser entièrement. */
PageFormat page_format_detecter(const char *source);

/* Même choix, mais l’extension du fichier (.lui, .page, .lucp) est
 * prioritaire : elle exprime l’intention de l’auteur. */
PageFormat page_format_du_chemin(const char *source, const char *fichier);

/* Analyse une source .lui. Renvoie NULL et signale l’erreur en cas d’échec. */
PageDocument *page_lui_analyser(const char *source, const char *fichier);

/* Analyse une source .page. Renvoie NULL et signale l’erreur en cas d’échec. */
PageDocument *page_page_analyser(const char *source, const char *fichier);

/* Analyse une source quelconque : .lui, .lucp puis .page.
 * L’erreur rapportée est celle de l’analyseur qui est allé le plus loin. */
PageDocument *page_analyser_auto(const char *source, const char *fichier);

#endif /* LUCIOLE_PAGE_FORMATS_H */
