/* ============================================================
 * page_arbre.h —— arbre syntaxique du langage d’interface Luciole
 *
 * Le langage d’interface (.lucp) partage les jetons, les expressions,
 * les instructions et l’environnement d’exécution de Luciole. Ce fichier
 * ne décrit que ce qui lui est propre : la structure d’une page.
 * ============================================================ */

#ifndef LUCIOLE_PAGE_ARBRE_H
#define LUCIOLE_PAGE_ARBRE_H

#include "arbre.h"

/* ------------------------------------------------------------------
 * Valeurs d’attribut
 *
 * Une valeur est soit un littéral (texte, nombre, booléen, mot
 * symbolique comme « colonne »), soit une expression Luciole placée
 * entre parenthèses. Aucune valeur n’est traduite en HTML ou en CSS.
 * ------------------------------------------------------------------ */
typedef enum {
    PAGE_V_TEXTE,
    PAGE_V_NOMBRE,
    PAGE_V_BOOLEEN,
    PAGE_V_MOT,
    PAGE_V_EXPRESSION
} PageGenreValeur;

typedef struct {
    PageGenreValeur genre;
    char *texte;       /* PAGE_V_TEXTE / PAGE_V_MOT */
    double nombre;     /* PAGE_V_NOMBRE */
    bool booleen;      /* PAGE_V_BOOLEEN */
    Noeud *expression; /* PAGE_V_EXPRESSION */
    Position position;
} PageValeur;

typedef struct {
    char *nom;
    PageValeur *valeurs;
    size_t nombre_valeurs;
    Position position;
} PageAttribut;

/* ------------------------------------------------------------------
 * Nœuds d’interface
 * ------------------------------------------------------------------ */
typedef enum {
    PAGE_N_ELEMENT,     /* colonne, texte, bouton, tableau… */
    PAGE_N_SI,          /* rendu conditionnel */
    PAGE_N_POUR,        /* rendu répété */
    PAGE_N_UTILISER     /* composant déclaré par l’utilisateur */
} PageGenreNoeud;

typedef struct PageModele {
    PageGenreNoeud genre;
    Position position;

    /* PAGE_N_ELEMENT */
    char *type;
    PageValeur *contenu;     /* contenu principal facultatif */
    PageAttribut *attributs;
    size_t nombre_attributs;

    /* PAGE_N_SI */
    Noeud *condition;
    struct PageModele **sinon;
    size_t nombre_sinon;

    /* PAGE_N_POUR */
    char *variable;
    Noeud *iterable;

    /* PAGE_N_UTILISER */
    char *composant;
    PageValeur *arguments;
    size_t nombre_arguments;

    /* enfants (éléments conteneurs, corps de si / pour) */
    struct PageModele **enfants;
    size_t nombre_enfants;
} PageModele;

/* ------------------------------------------------------------------
 * Déclarations de page
 * ------------------------------------------------------------------ */
typedef struct {
    char *nom;
    Noeud *expression;
    bool derive;       /* état réactif ou valeur dérivée */
    Position position;
} PageEtat;

typedef struct {
    char *nom;             /* « sombre », « clair »… */
    PageAttribut *entrees;
    size_t nombre_entrees;
    Position position;
} PageTheme;

typedef struct {
    char *selecteur;       /* « carte », « .primaire », « bouton.primaire » */
    char *etat;            /* NULL, « survol », « focus », « actif »… */
    PageAttribut *declarations;
    size_t nombre_declarations;
    Position position;
} PageStyle;

typedef struct {
    char *nom;
    PageModele **racine;
    size_t nombre_racine;
    Position position;
} PageVue;

typedef struct {
    char *chemin;
    char *vue;
    Position position;
} PageRoute;

typedef struct {
    char *nom;             /* paramètre */
    Position position;
} PageParametre;

typedef struct {
    char *nom;
    PageParametre *parametres;
    size_t nombre_parametres;
    PageModele **corps;
    size_t nombre_corps;
    Position position;
} PageComposant;

typedef struct {
    char *titre;
    char *theme;               /* thème actif facultatif */
    Position position;

    PageEtat *etats;
    size_t nombre_etats;

    Instruction **fonctions;   /* fonctions et instructions de page */
    size_t nombre_fonctions;

    Instruction **demarrage;
    size_t nombre_demarrage;
    Instruction **demontage;
    size_t nombre_demontage;

    PageStyle *styles;
    size_t nombre_styles;

    PageTheme *themes;
    size_t nombre_themes;

    PageVue *vues;
    size_t nombre_vues;

    PageRoute *routes;
    size_t nombre_routes;

    PageComposant *composants;
    size_t nombre_composants;

    PageModele **racine;
    size_t nombre_racine;

    /* modules inclus (chemins relatifs au fichier courant) */
    char **inclusions;
    size_t nombre_inclusions;
} PageDocument;

/* Construction / libération */
PageValeur *page_valeur_texte(const char *texte, Position pos);
PageValeur *page_valeur_mot(const char *mot, Position pos);
PageValeur *page_valeur_nombre(double n, Position pos);
PageValeur *page_valeur_booleen(bool b, Position pos);
PageValeur *page_valeur_expression(Noeud *n, Position pos);
void page_valeur_liberer(PageValeur *v);

PageModele *page_modele_creer(PageGenreNoeud genre, Position pos);
void page_modele_liberer(PageModele *n);

void page_attribut_liberer(PageAttribut *a);
PageAttribut *page_attribut_ajouter(PageAttribut **liste, size_t *nombre,
                                    const char *nom, Position pos);

void page_document_liberer(PageDocument *document);
PageDocument *page_document_creer(void);

/* Recherche dans un document */
const PageComposant *page_document_composant(const PageDocument *d,
                                             const char *nom);
const PageVue *page_document_vue(const PageDocument *d, const char *nom);

#endif /* LUCIOLE_PAGE_ARBRE_H */
