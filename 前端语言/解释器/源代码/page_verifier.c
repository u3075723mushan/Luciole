/* ============================================================
 * page_verifier.c —— vérification sémantique du langage .lucp
 * ============================================================ */

#include "page_grammaire.h"
#include "page_style.h"
#include "page_runtime.h"
#include "page_util.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *resoudre_theme(void *contexte, const char *cle)
{
    const PageDocument *doc = contexte;
    const PageTheme *theme = NULL;

    if (doc->theme != NULL) {
        for (size_t i = 0; i < doc->nombre_themes; i++) {
            if (page_texte_egal(doc->themes[i].nom, doc->theme)) {
                theme = &doc->themes[i];
                break;
            }
        }
    }
    if (theme == NULL && doc->nombre_themes > 0) {
        theme = &doc->themes[0];
    }
    if (theme == NULL) {
        return NULL;
    }
    for (size_t i = 0; i < theme->nombre_entrees; i++) {
        if (page_texte_egal(theme->entrees[i].nom, cle) &&
            theme->entrees[i].nombre_valeurs > 0 &&
            theme->entrees[i].valeurs[0].genre == PAGE_V_TEXTE) {
            return theme->entrees[i].valeurs[0].texte;
        }
    }
    return NULL;
}

static void diagnostic(PageDiagnostics *sortie, Position pos,
                       const char *format, ...)
{
    va_list ap;
    char tampon[1024];
    PageDiagnostic *nouveaux;

    va_start(ap, format);
    vsnprintf(tampon, sizeof tampon, format, ap);
    va_end(ap);
    nouveaux = realloc(sortie->elements,
                       (sortie->nombre + 1) * sizeof *nouveaux);
    if (nouveaux == NULL) {
        return;
    }
    sortie->elements = nouveaux;
    sortie->elements[sortie->nombre].message = page_dupliquer(tampon);
    sortie->elements[sortie->nombre].position = pos;
    sortie->nombre++;
}

static void verifier_style(const PageDocument *doc, PageStyle *style,
                           PageDiagnostics *sortie)
{
    PageSelecteur selecteur;

    (void)doc;
    if (!page_selecteur_analyser(style->selecteur, &selecteur)) {
        diagnostic(sortie, style->position,
                   "Sélecteur de style invalide : « %s ».", style->selecteur);
        return;
    }
    page_selecteur_liberer(&selecteur);
    if (style->nombre_declarations == 0) {
        bool a_etats = false;

        for (size_t i = 0; i < doc->nombre_styles; i++) {
            if (style->etat == NULL && doc->styles[i].etat != NULL &&
                page_texte_egal(doc->styles[i].selecteur, style->selecteur)) {
                a_etats = true;
                break;
            }
        }
        if (!a_etats) {
            diagnostic(sortie, style->position,
                       "Le bloc de style « %s » ne déclare aucune propriété.",
                       style->selecteur);
        }
    }
    for (size_t i = 0; i < style->nombre_declarations; i++) {
        PageAttribut *a = &style->declarations[i];
        PageStyleCalcule test;

        bool expression = false;
        for (size_t k = 0; k < a->nombre_valeurs; k++) {
            if (a->valeurs[k].genre == PAGE_V_EXPRESSION) {
                expression = true;
            }
        }
        page_style_initialiser(&test, NULL);
        if (!expression &&
            !page_style_appliquer(&test, a->nom, a->valeurs, a->nombre_valeurs,
                                  resoudre_theme, (void *)doc)) {
            diagnostic(sortie, a->position,
                       "Propriété de style inconnue : « %s ».", a->nom);
        }
        free(test.police);
    }
}

static void verifier_noeud(const PageDocument *doc, PageModele *noeud,
                           PageDiagnostics *sortie)
{
    if (noeud->genre == PAGE_N_ELEMENT) {
        PageGenreElement genre = page_grammaire_element(noeud->type);

        if (genre == PAGE_ELEMENT_INCONNU) {
            diagnostic(sortie, noeud->position,
                       "Élément inconnu : « %s ».", noeud->type);
        }
        for (size_t i = 0; i < noeud->nombre_attributs; i++) {
            PageAttribut *a = &noeud->attributs[i];
            PageStyleCalcule test;

            bool expression = false;
            for (size_t k = 0; k < a->nombre_valeurs; k++) {
                if (a->valeurs[k].genre == PAGE_V_EXPRESSION) {
                    expression = true;
                }
            }
            page_style_initialiser(&test, noeud->type);
            if (!expression && !page_grammaire_attribut(a->nom) &&
                !page_grammaire_attribut_composant(a->nom) &&
                !page_grammaire_evenement(a->nom) &&
                !page_style_appliquer(&test, a->nom, a->valeurs,
                                      a->nombre_valeurs, resoudre_theme,
                                      (void *)doc)) {
                diagnostic(sortie, a->position,
                           "Attribut inconnu : « %s » sur <%s>.",
                           a->nom, noeud->type);
            }
            free(test.police);
        }
    } else if (noeud->genre == PAGE_N_UTILISER) {
        const PageComposant *composant =
            page_document_composant(doc, noeud->composant);

        if (composant == NULL) {
            diagnostic(sortie, noeud->position,
                       "Composant inconnu : « %s ».", noeud->composant);
        } else if (composant->nombre_parametres != noeud->nombre_arguments) {
            diagnostic(sortie, noeud->position,
                       "Le composant « %s » attend %zu argument(s), en reçoit %zu.",
                       noeud->composant, composant->nombre_parametres,
                       noeud->nombre_arguments);
        }
    }
    for (size_t i = 0; i < noeud->nombre_enfants; i++) {
        verifier_noeud(doc, noeud->enfants[i], sortie);
    }
    for (size_t i = 0; i < noeud->nombre_sinon; i++) {
        verifier_noeud(doc, noeud->sinon[i], sortie);
    }
}

bool page_verifier_document(const PageDocument *document, PageDiagnostics *sortie)
{
    if (document == NULL || sortie == NULL) {
        return false;
    }
    sortie->elements = NULL;
    sortie->nombre = 0;

    for (size_t i = 0; i < document->nombre_styles; i++) {
        verifier_style(document, &document->styles[i], sortie);
    }
    for (size_t i = 0; i < document->nombre_routes; i++) {
        PageRoute *route = &document->routes[i];

        if (page_document_vue(document, route->vue) == NULL) {
            diagnostic(sortie, route->position,
                       "La route « %s » pointe vers une vue inconnue : « %s ».",
                       route->chemin, route->vue);
        }
        for (size_t k = 0; k < i; k++) {
            if (page_texte_egal(document->routes[k].chemin, route->chemin)) {
                diagnostic(sortie, route->position,
                           "La route « %s » est déclarée deux fois.", route->chemin);
            }
        }
    }
    for (size_t i = 0; i < document->nombre_composants; i++) {
        for (size_t k = 0; k < i; k++) {
            if (page_texte_egal(document->composants[k].nom,
                                document->composants[i].nom)) {
                diagnostic(sortie, document->composants[i].position,
                           "Le composant « %s » est déclaré deux fois.",
                           document->composants[i].nom);
            }
        }
        for (size_t k = 0; k < document->composants[i].nombre_corps; k++) {
            verifier_noeud(document, document->composants[i].corps[k], sortie);
        }
    }
    for (size_t i = 0; i < document->nombre_vues; i++) {
        for (size_t k = 0; k < document->vues[i].nombre_racine; k++) {
            verifier_noeud(document, document->vues[i].racine[k], sortie);
        }
    }
    for (size_t i = 0; i < document->nombre_racine; i++) {
        verifier_noeud(document, document->racine[i], sortie);
    }
    if (document->nombre_routes > 0 && document->nombre_vues == 0) {
        diagnostic(sortie, document->position,
                   "Des routes sont déclarées sans aucune vue.");
    }
    return sortie->nombre == 0;
}

void page_diagnostics_liberer(PageDiagnostics *diagnostics)
{
    if (diagnostics == NULL) {
        return;
    }
    for (size_t i = 0; i < diagnostics->nombre; i++) {
        free(diagnostics->elements[i].message);
    }
    free(diagnostics->elements);
    diagnostics->elements = NULL;
    diagnostics->nombre = 0;
}
