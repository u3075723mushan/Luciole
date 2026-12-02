#include "page_arbre.h"

#include "page_util.h"

#include <stdlib.h>
#include <string.h>

PageDocument *page_document_creer(void)
{
    PageDocument *d = calloc(1, sizeof *d);

    return d;
}

PageValeur *page_valeur_texte(const char *texte, Position pos)
{
    PageValeur *v = calloc(1, sizeof *v);

    if (v == NULL) {
        return NULL;
    }
    v->genre = PAGE_V_TEXTE;
    v->texte = page_dupliquer(texte);
    v->position = pos;
    return v;
}

PageValeur *page_valeur_mot(const char *mot, Position pos)
{
    PageValeur *v = calloc(1, sizeof *v);

    if (v == NULL) {
        return NULL;
    }
    v->genre = PAGE_V_MOT;
    v->texte = page_dupliquer(mot);
    v->position = pos;
    return v;
}

PageValeur *page_valeur_nombre(double n, Position pos)
{
    PageValeur *v = calloc(1, sizeof *v);

    if (v == NULL) {
        return NULL;
    }
    v->genre = PAGE_V_NOMBRE;
    v->nombre = n;
    v->position = pos;
    return v;
}

PageValeur *page_valeur_booleen(bool b, Position pos)
{
    PageValeur *v = calloc(1, sizeof *v);

    if (v == NULL) {
        return NULL;
    }
    v->genre = PAGE_V_BOOLEEN;
    v->booleen = b;
    v->position = pos;
    return v;
}

PageValeur *page_valeur_expression(Noeud *n, Position pos)
{
    PageValeur *v = calloc(1, sizeof *v);

    if (v == NULL) {
        return NULL;
    }
    v->genre = PAGE_V_EXPRESSION;
    v->expression = n;
    v->position = pos;
    return v;
}

void page_valeur_liberer(PageValeur *v)
{
    if (v == NULL) {
        return;
    }
    free(v->texte);
    if (v->expression != NULL) {
        noeud_liberer(v->expression);
    }
    free(v);
}

PageModele *page_modele_creer(PageGenreNoeud genre, Position pos)
{
    PageModele *n = calloc(1, sizeof *n);

    if (n == NULL) {
        return NULL;
    }
    n->genre = genre;
    n->position = pos;
    return n;
}

PageAttribut *page_attribut_ajouter(PageAttribut **liste, size_t *nombre,
                                    const char *nom, Position pos)
{
    PageAttribut *nouveaux;
    PageAttribut *a;

    nouveaux = realloc(*liste, (*nombre + 1) * sizeof **liste);
    if (nouveaux == NULL) {
        return NULL;
    }
    *liste = nouveaux;
    a = &nouveaux[*nombre];
    memset(a, 0, sizeof *a);
    a->nom = page_dupliquer(nom);
    a->position = pos;
    (*nombre)++;
    return a;
}

/* Libère le contenu de valeurs stockées dans un tableau (sans libérer
 * le tableau : le pointeur d’un élément n’est pas une allocation). */
static void page_valeur_libre_tableau(PageValeur *valeurs, size_t nombre)
{
    for (size_t i = 0; i < nombre; i++) {
        free(valeurs[i].texte);
        if (valeurs[i].expression != NULL) {
            noeud_liberer(valeurs[i].expression);
        }
        valeurs[i].texte = NULL;
        valeurs[i].expression = NULL;
    }
}

static void page_attributs_liberer(PageAttribut *attributs, size_t nombre)
{
    if (attributs == NULL) {
        return;
    }
    for (size_t i = 0; i < nombre; i++) {
        free(attributs[i].nom);
        page_valeur_libre_tableau(attributs[i].valeurs, attributs[i].nombre_valeurs);
        free(attributs[i].valeurs);
    }
    free(attributs);
}

void page_attribut_liberer(PageAttribut *a)
{
    if (a == NULL) {
        return;
    }
    free(a->nom);
    page_valeur_libre_tableau(a->valeurs, a->nombre_valeurs);
    free(a->valeurs);
    free(a);
}

void page_modele_liberer(PageModele *n)
{
    if (n == NULL) {
        return;
    }
    free(n->type);
    if (n->contenu != NULL) {
        page_valeur_liberer(n->contenu);
    }
    page_attributs_liberer(n->attributs, n->nombre_attributs);
    if (n->condition != NULL) {
        noeud_liberer(n->condition);
    }
    for (size_t i = 0; i < n->nombre_sinon; i++) {
        page_modele_liberer(n->sinon[i]);
    }
    free(n->sinon);
    free(n->variable);
    if (n->iterable != NULL) {
        noeud_liberer(n->iterable);
    }
    free(n->composant);
    page_valeur_libre_tableau(n->arguments, n->nombre_arguments);
    free(n->arguments);
    for (size_t i = 0; i < n->nombre_enfants; i++) {
        page_modele_liberer(n->enfants[i]);
    }
    free(n->enfants);
    free(n);
}

static void page_etats_liberer(PageEtat *etats, size_t nombre)
{
    for (size_t i = 0; i < nombre; i++) {
        free(etats[i].nom);
        noeud_liberer(etats[i].expression);
    }
    free(etats);
}

static void page_styles_liberer(PageStyle *styles, size_t nombre)
{
    for (size_t i = 0; i < nombre; i++) {
        free(styles[i].selecteur);
        free(styles[i].etat);
        page_attributs_liberer(styles[i].declarations, styles[i].nombre_declarations);
    }
    free(styles);
}

static void page_themes_liberer(PageTheme *themes, size_t nombre)
{
    for (size_t i = 0; i < nombre; i++) {
        free(themes[i].nom);
        page_attributs_liberer(themes[i].entrees, themes[i].nombre_entrees);
    }
    free(themes);
}

static void page_vues_liberer(PageVue *vues, size_t nombre)
{
    for (size_t i = 0; i < nombre; i++) {
        free(vues[i].nom);
        for (size_t k = 0; k < vues[i].nombre_racine; k++) {
            page_modele_liberer(vues[i].racine[k]);
        }
        free(vues[i].racine);
    }
    free(vues);
}

static void page_routes_liberer(PageRoute *routes, size_t nombre)
{
    for (size_t i = 0; i < nombre; i++) {
        free(routes[i].chemin);
        free(routes[i].vue);
    }
    free(routes);
}

static void page_composants_liberer(PageComposant *composants, size_t nombre)
{
    for (size_t i = 0; i < nombre; i++) {
        free(composants[i].nom);
        for (size_t k = 0; k < composants[i].nombre_parametres; k++) {
            free(composants[i].parametres[k].nom);
        }
        free(composants[i].parametres);
        for (size_t k = 0; k < composants[i].nombre_corps; k++) {
            page_modele_liberer(composants[i].corps[k]);
        }
        free(composants[i].corps);
    }
    free(composants);
}

void page_document_liberer(PageDocument *d)
{
    if (d == NULL) {
        return;
    }
    free(d->titre);
    free(d->theme);
    page_etats_liberer(d->etats, d->nombre_etats);
    instructions_liberer(d->fonctions, d->nombre_fonctions);
    instructions_liberer(d->demarrage, d->nombre_demarrage);
    instructions_liberer(d->demontage, d->nombre_demontage);
    page_styles_liberer(d->styles, d->nombre_styles);
    page_themes_liberer(d->themes, d->nombre_themes);
    page_vues_liberer(d->vues, d->nombre_vues);
    page_routes_liberer(d->routes, d->nombre_routes);
    page_composants_liberer(d->composants, d->nombre_composants);
    for (size_t i = 0; i < d->nombre_racine; i++) {
        page_modele_liberer(d->racine[i]);
    }
    free(d->racine);
    for (size_t i = 0; i < d->nombre_inclusions; i++) {
        free(d->inclusions[i]);
    }
    free(d->inclusions);
    free(d);
}

const PageComposant *page_document_composant(const PageDocument *d, const char *nom)
{
    if (d == NULL || nom == NULL) {
        return NULL;
    }
    for (size_t i = 0; i < d->nombre_composants; i++) {
        if (page_texte_egal(d->composants[i].nom, nom)) {
            return &d->composants[i];
        }
    }
    return NULL;
}

const PageVue *page_document_vue(const PageDocument *d, const char *nom)
{
    if (d == NULL || nom == NULL) {
        return NULL;
    }
    for (size_t i = 0; i < d->nombre_vues; i++) {
        if (page_texte_egal(d->vues[i].nom, nom)) {
            return &d->vues[i];
        }
    }
    return NULL;
}
