/* ============================================================
 * page_style.h —— modèle de style Luciole
 *
 * Aucune feuille CSS n’est lue : les déclarations viennent des blocs
 * « style » du document .lucp, du thème actif et des attributs en ligne.
 * ============================================================ */

#ifndef LUCIOLE_PAGE_STYLE_H
#define LUCIOLE_PAGE_STYLE_H

#include "page_arbre.h"

typedef struct {
    double r, g, b, a;
} PageCouleur;

typedef enum {
    PAGE_ALIGNER_DEBUT,
    PAGE_ALIGNER_CENTRE,
    PAGE_ALIGNER_FIN,
    PAGE_ALIGNER_ETIRE
} PageAlignement;

typedef enum {
    PAGE_JUSTIFIER_DEBUT,
    PAGE_JUSTIFIER_CENTRE,
    PAGE_JUSTIFIER_FIN,
    PAGE_JUSTIFIER_ESPACE,
    PAGE_JUSTIFIER_ENTRE
} PageJustification;

typedef enum {
    PAGE_DISPOSITION_COLONNE,
    PAGE_DISPOSITION_RANGEE,
    PAGE_DISPOSITION_GRILLE,
    PAGE_DISPOSITION_EMPILE,
    PAGE_DISPOSITION_ABSOLU
} PageDisposition;

typedef struct {
    /* couleurs */
    PageCouleur fond;
    PageCouleur couleur;
    PageCouleur bord_couleur;
    PageCouleur ombre_couleur;
    PageCouleur degrade_vers;
    bool a_fond, a_couleur, a_bord_couleur, a_ombre_couleur, a_degrade;

    /* traits */
    double bord;
    double rayon;
    double ombre_x, ombre_y, ombre_flou;
    double opacite;
    double degrade_angle;

    /* texte */
    char *police;
    double taille;
    bool gras, italique, souligne, majuscules;
    PageAlignement alignement;
    double interligne;

    /* mise en page */
    PageDisposition disposition;
    double espace;
    double marge[4]; /* haut, droite, bas, gauche */
    double largeur, hauteur;      /* -1 = automatique */
    double min_largeur, max_largeur;
    double min_hauteur, max_hauteur;
    double poids;
    bool remplir;
    bool enrouler;
    PageAlignement aligner;
    PageJustification justifier;
    int colonnes;
    double ecart;
    bool position_absolue;
    double x, y;
    bool visible;
    bool couper_texte;
    double hauteur_ligne_min;
} PageStyleCalcule;

/* Sélecteur : « carte », « .primaire », « bouton.primaire#envoi »,
 * éventuellement descendant : « carte .titre ». */
typedef struct {
    char *type;
    char **classes;
    size_t nombre_classes;
    char *id;
} PageComposantSelecteur;

typedef struct {
    char *texte;
    PageComposantSelecteur *composants;
    size_t nombre_composants;
    int specificite;
} PageSelecteur;

typedef struct PageCibleStyle {
    const char *type;
    const char *id;
    const char **classes;
    size_t nombre_classes;
    bool survol;
    bool focus;
    bool actif;
    bool desactive;
    bool selectionne;
    const struct PageCibleStyle *parent;
} PageCibleStyle;

/* Couleurs */
bool page_couleur_analyser(const char *texte, PageCouleur *sortie);
PageCouleur page_couleur_rgba(double r, double g, double b, double a);
PageCouleur page_couleur_melanger(PageCouleur a, PageCouleur b, double part);

/* Sélecteurs */
bool page_selecteur_analyser(const char *texte, PageSelecteur *sortie);
void page_selecteur_liberer(PageSelecteur *s);
bool page_selecteur_correspond(const PageSelecteur *s, const PageCibleStyle *cible);

/* Style */
void page_style_initialiser(PageStyleCalcule *style, const char *type);
void page_style_defaut_theme(PageStyleCalcule *style);
void page_style_heriter(PageStyleCalcule *enfant, const PageStyleCalcule *parent);

/* Applique une déclaration issue d’un bloc de style ou d’un attribut.
 * « resolveur » transforme « @clé » en valeur concrète (thème). */
typedef const char *(*PageResolveurTheme)(void *contexte, const char *cle);
bool page_style_appliquer(PageStyleCalcule *style, const char *propriete,
                          PageValeur *valeurs, size_t nombre,
                          PageResolveurTheme resolveur, void *contexte);
bool page_style_appliquer_texte(PageStyleCalcule *style, const char *propriete,
                                const char *valeur, PageResolveurTheme resolveur,
                                void *contexte);

const char *page_style_valeur_texte(const PageValeur *v);
double page_style_valeur_nombre(const PageValeur *v, double defaut);

#endif /* LUCIOLE_PAGE_STYLE_H */
