#include "page_style.h"

#include "page_util.h"

#include <ctype.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------------
 * Couleurs
 * ------------------------------------------------------------------ */
static int hexa_valeur(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

PageCouleur page_couleur_rgba(double r, double g, double b, double a)
{
    PageCouleur c;

    c.r = r;
    c.g = g;
    c.b = b;
    c.a = a;
    return c;
}

bool page_couleur_analyser(const char *texte, PageCouleur *sortie)
{
    static const struct {
        const char *nom;
        PageCouleur couleur;
    } NOMMEES[] = {
        {"transparent", {0, 0, 0, 0}},
        {"noir", {0, 0, 0, 1}},
        {"blanc", {1, 1, 1, 1}},
        {"rouge", {0.90, 0.22, 0.27, 1}},
        {"vert", {0.18, 0.70, 0.44, 1}},
        {"bleu", {0.20, 0.51, 0.96, 1}},
        {"jaune", {0.98, 0.80, 0.18, 1}},
        {"orange", {0.95, 0.55, 0.18, 1}},
        {"violet", {0.60, 0.35, 0.90, 1}},
        {"gris", {0.55, 0.58, 0.62, 1}},
        {"gris_clair", {0.85, 0.87, 0.90, 1}},
        {"gris_fonce", {0.25, 0.28, 0.33, 1}},
        {"succes", {0.18, 0.70, 0.44, 1}},
        {"erreur", {0.90, 0.22, 0.27, 1}},
        {"alerte", {0.98, 0.68, 0.20, 1}},
        {"info", {0.20, 0.51, 0.96, 1}}
    };

    if (texte == NULL || sortie == NULL) {
        return false;
    }
    if (texte[0] == '#') {
        size_t n = strlen(texte + 1);
        int v[8];

        if (n != 3 && n != 4 && n != 6 && n != 8) {
            return false;
        }
        for (size_t i = 0; i < n; i++) {
            v[i] = hexa_valeur(texte[i + 1]);
            if (v[i] < 0) {
                return false;
            }
        }
        if (n <= 4) {
            sortie->r = (double)(v[0] * 16 + v[0]) / 255.0;
            sortie->g = (double)(v[1] * 16 + v[1]) / 255.0;
            sortie->b = (double)(v[2] * 16 + v[2]) / 255.0;
            sortie->a = n == 4 ? (double)(v[3] * 16 + v[3]) / 255.0 : 1.0;
        } else {
            sortie->r = (double)(v[0] * 16 + v[1]) / 255.0;
            sortie->g = (double)(v[2] * 16 + v[3]) / 255.0;
            sortie->b = (double)(v[4] * 16 + v[5]) / 255.0;
            sortie->a = n == 8 ? (double)(v[6] * 16 + v[7]) / 255.0 : 1.0;
        }
        return true;
    }
    for (size_t i = 0; i < sizeof NOMMEES / sizeof NOMMEES[0]; i++) {
        if (page_texte_egal(NOMMEES[i].nom, texte)) {
            *sortie = NOMMEES[i].couleur;
            return true;
        }
    }
    return false;
}

PageCouleur page_couleur_melanger(PageCouleur a, PageCouleur b, double part)
{
    PageCouleur c;

    c.r = a.r + (b.r - a.r) * part;
    c.g = a.g + (b.g - a.g) * part;
    c.b = a.b + (b.b - a.b) * part;
    c.a = a.a + (b.a - a.a) * part;
    return c;
}

/* ------------------------------------------------------------------
 * Sélecteurs
 * ------------------------------------------------------------------ */
static void composant_liberer(PageComposantSelecteur *c)
{
    free(c->type);
    for (size_t i = 0; i < c->nombre_classes; i++) {
        free(c->classes[i]);
    }
    free(c->classes);
    free(c->id);
}

void page_selecteur_liberer(PageSelecteur *s)
{
    if (s == NULL) {
        return;
    }
    for (size_t i = 0; i < s->nombre_composants; i++) {
        composant_liberer(&s->composants[i]);
    }
    free(s->composants);
    free(s->texte);
    memset(s, 0, sizeof *s);
}

static bool analyser_composant(const char *texte, size_t debut, size_t fin,
                               PageComposantSelecteur *c)
{
    size_t i = debut;

    memset(c, 0, sizeof *c);
    /* type initial */
    while (i < fin && texte[i] != '.' && texte[i] != '#') {
        i++;
    }
    if (i > debut) {
        c->type = page_dupliquer_n(texte + debut, i - debut);
        c->type[0] = (char)tolower((unsigned char)c->type[0]);
    }
    while (i < fin) {
        char marque = texte[i];
        size_t d;

        i++;
        d = i;
        while (i < fin && texte[i] != '.' && texte[i] != '#') {
            i++;
        }
        if (i == d) {
            return false;
        }
        if (marque == '.') {
            char **nouveaux = realloc(c->classes,
                                      (c->nombre_classes + 1) * sizeof *nouveaux);
            if (nouveaux == NULL) {
                return false;
            }
            c->classes = nouveaux;
            c->classes[c->nombre_classes++] = page_dupliquer_n(texte + d, i - d);
        } else if (marque == '#') {
            free(c->id);
            c->id = page_dupliquer_n(texte + d, i - d);
        }
    }
    return true;
}

bool page_selecteur_analyser(const char *texte, PageSelecteur *sortie)
{
    size_t debut = 0;
    size_t n = strlen(texte);

    memset(sortie, 0, sizeof *sortie);
    sortie->texte = page_dupliquer(texte);
    for (size_t i = 0; i <= n; i++) {
        if (i == n || texte[i] == ' ' || texte[i] == '>' || texte[i] == '\t') {
            if (i > debut) {
                PageComposantSelecteur *nouveaux;
                PageComposantSelecteur c;

                if (!analyser_composant(texte, debut, i, &c)) {
                    composant_liberer(&c);
                    page_selecteur_liberer(sortie);
                    return false;
                }
                nouveaux = realloc(sortie->composants,
                                   (sortie->nombre_composants + 1) * sizeof *nouveaux);
                if (nouveaux == NULL) {
                    composant_liberer(&c);
                    page_selecteur_liberer(sortie);
                    return false;
                }
                sortie->composants = nouveaux;
                sortie->composants[sortie->nombre_composants++] = c;
            }
            debut = i + 1;
        }
    }
    if (sortie->nombre_composants == 0) {
        page_selecteur_liberer(sortie);
        return false;
    }
    sortie->specificite = 0;
    for (size_t i = 0; i < sortie->nombre_composants; i++) {
        PageComposantSelecteur *c = &sortie->composants[i];

        sortie->specificite += (c->id != NULL ? 100 : 0) +
                               (int)c->nombre_classes * 10 +
                               (c->type != NULL && strcmp(c->type, "*") != 0 ? 1 : 0);
    }
    return true;
}

static bool composant_correspond(const PageComposantSelecteur *c,
                                 const PageCibleStyle *cible)
{
    if (c->type != NULL && strcmp(c->type, "*") != 0) {
        if (cible->type == NULL || strcmp(c->type, cible->type) != 0) {
            return false;
        }
    }
    if (c->id != NULL) {
        if (cible->id == NULL || strcmp(c->id, cible->id) != 0) {
            return false;
        }
    }
    for (size_t i = 0; i < c->nombre_classes; i++) {
        bool trouve = false;

        for (size_t k = 0; k < cible->nombre_classes; k++) {
            if (cible->classes[k] != NULL &&
                strcmp(cible->classes[k], c->classes[i]) == 0) {
                trouve = true;
                break;
            }
        }
        if (!trouve) {
            return false;
        }
    }
    return true;
}

bool page_selecteur_correspond(const PageSelecteur *s, const PageCibleStyle *cible)
{
    size_t i;
    const PageCibleStyle *noeud = cible;

    if (s->nombre_composants == 0 || cible == NULL) {
        return false;
    }
    i = s->nombre_composants - 1;
    if (!composant_correspond(&s->composants[i], noeud)) {
        return false;
    }
    noeud = noeud->parent;
    while (i > 0 && noeud != NULL) {
        if (composant_correspond(&s->composants[i - 1], noeud)) {
            i--;
        }
        noeud = noeud->parent;
    }
    return i == 0;
}

/* ------------------------------------------------------------------
 * Valeurs
 * ------------------------------------------------------------------ */
const char *page_style_valeur_texte(const PageValeur *v)
{
    if (v == NULL) {
        return NULL;
    }
    if (v->genre == PAGE_V_TEXTE || v->genre == PAGE_V_MOT) {
        return v->texte;
    }
    return NULL;
}

double page_style_valeur_nombre(const PageValeur *v, double defaut)
{
    if (v == NULL) {
        return defaut;
    }
    if (v->genre == PAGE_V_NOMBRE) {
        return v->nombre;
    }
    if (v->genre == PAGE_V_TEXTE && v->texte != NULL) {
        return strtod(v->texte, NULL);
    }
    return defaut;
}

/* ------------------------------------------------------------------
 * Style par défaut
 * ------------------------------------------------------------------ */
void page_style_initialiser(PageStyleCalcule *style, const char *type)
{
    memset(style, 0, sizeof *style);
    style->opacite = 1.0;
    style->interligne = 1.35;
    style->taille = 14.0;
    style->disposition = PAGE_DISPOSITION_COLONNE;
    style->aligner = PAGE_ALIGNER_ETIRE;
    style->justifier = PAGE_JUSTIFIER_DEBUT;
    style->largeur = -1;
    style->hauteur = -1;
    style->min_largeur = 0;
    style->max_largeur = 1e9;
    style->min_hauteur = 0;
    style->max_hauteur = 1e9;
    style->poids = 0;
    style->colonnes = 1;
    style->visible = true;
    style->marge[0] = style->marge[1] = style->marge[2] = style->marge[3] = 0;
    style->couleur = page_couleur_rgba(0.90, 0.93, 0.97, 1);
    style->fond = page_couleur_rgba(0, 0, 0, 0);
    style->bord_couleur = page_couleur_rgba(1, 1, 1, 0.12);
    style->ombre_couleur = page_couleur_rgba(0, 0, 0, 0.35);
    style->degrade_vers = page_couleur_rgba(0, 0, 0, 0);
    style->degrade_angle = 90;

    if (type == NULL) {
        return;
    }
    if (strcmp(type, "rangée") == 0 || strcmp(type, "rangee") == 0 ||
        strcmp(type, "barre") == 0) {
        style->disposition = PAGE_DISPOSITION_RANGEE;
    } else if (strcmp(type, "grille") == 0) {
        style->disposition = PAGE_DISPOSITION_GRILLE;
    } else if (strcmp(type, "empilé") == 0 || strcmp(type, "empile") == 0) {
        style->disposition = PAGE_DISPOSITION_EMPILE;
    } else if (strcmp(type, "absolu") == 0) {
        style->disposition = PAGE_DISPOSITION_ABSOLU;
        style->position_absolue = true;
    }
    if (strcmp(type, "bouton") == 0 || strcmp(type, "badge") == 0 ||
        strcmp(type, "case") == 0 || strcmp(type, "radio") == 0 ||
        strcmp(type, "interrupteur") == 0 || strcmp(type, "curseur") == 0) {
        style->aligner = PAGE_ALIGNER_DEBUT;
    }
    if (strcmp(type, "titre") == 0) {
        style->taille = 30;
        style->gras = true;
        style->a_couleur = true;
    } else if (strcmp(type, "sous_titre") == 0) {
        style->taille = 20;
        style->gras = true;
    } else if (strcmp(type, "texte") == 0) {
        style->taille = 14;
    } else if (strcmp(type, "étiquette") == 0 || strcmp(type, "etiquette") == 0) {
        style->taille = 12;
        style->gras = true;
    } else if (strcmp(type, "bouton") == 0) {
        style->a_fond = true;
        style->marge[0] = 9;
        style->marge[1] = 16;
        style->marge[2] = 9;
        style->marge[3] = 16;
        style->rayon = 7;
        style->alignement = PAGE_ALIGNER_CENTRE;
        style->fond = page_couleur_rgba(0.20, 0.29, 0.40, 1);
    } else if (strcmp(type, "champ") == 0 || strcmp(type, "champ_secret") == 0) {
        style->a_fond = true;
        style->marge[0] = 9;
        style->marge[1] = 12;
        style->marge[2] = 9;
        style->marge[3] = 12;
        style->rayon = 6;
        style->fond = page_couleur_rgba(1, 1, 1, 0.06);
        style->bord = 1;
    } else if (strcmp(type, "zone_texte") == 0) {
        style->a_fond = true;
        style->marge[0] = 10;
        style->marge[1] = 12;
        style->marge[2] = 10;
        style->marge[3] = 12;
        style->rayon = 6;
        style->fond = page_couleur_rgba(1, 1, 1, 0.06);
        style->bord = 1;
    } else if (strcmp(type, "carte") == 0 || strcmp(type, "panneau") == 0 ||
               strcmp(type, "section") == 0) {
        style->a_fond = true;
        style->marge[0] = 18;
        style->marge[1] = 18;
        style->marge[2] = 18;
        style->marge[3] = 18;
        style->espace = 10;
        style->rayon = 12;
        style->bord = 1;
        style->fond = page_couleur_rgba(1, 1, 1, 0.04);
    } else if (strcmp(type, "barre") == 0) {
        style->a_fond = true;
        style->disposition = PAGE_DISPOSITION_RANGEE;
        style->aligner = PAGE_ALIGNER_CENTRE;
        style->espace = 10;
        style->marge[0] = 8;
        style->marge[1] = 14;
        style->marge[2] = 8;
        style->marge[3] = 14;
        style->fond = page_couleur_rgba(1, 1, 1, 0.03);
    } else if (strcmp(type, "séparateur") == 0 || strcmp(type, "separateur") == 0) {
        style->a_fond = true;
        style->hauteur = 1;
        style->fond = page_couleur_rgba(1, 1, 1, 0.10);
    } else if (strcmp(type, "badge") == 0) {
        style->a_fond = true;
        style->taille = 12;
        style->marge[0] = 3;
        style->marge[1] = 8;
        style->marge[2] = 3;
        style->marge[3] = 8;
        style->rayon = 99;
        style->fond = page_couleur_rgba(0.20, 0.51, 0.96, 0.20);
    } else if (strcmp(type, "alerte") == 0) {
        style->a_fond = true;
        style->marge[0] = 10;
        style->marge[1] = 12;
        style->marge[2] = 10;
        style->marge[3] = 12;
        style->rayon = 6;
        style->fond = page_couleur_rgba(0.90, 0.22, 0.27, 0.15);
    } else if (strcmp(type, "info") == 0) {
        style->a_fond = true;
        style->marge[0] = 10;
        style->marge[1] = 12;
        style->marge[2] = 10;
        style->marge[3] = 12;
        style->rayon = 6;
        style->fond = page_couleur_rgba(0.20, 0.51, 0.96, 0.15);
    } else if (strcmp(type, "succès") == 0 || strcmp(type, "succes") == 0) {
        style->a_fond = true;
        style->marge[0] = 10;
        style->marge[1] = 12;
        style->marge[2] = 10;
        style->marge[3] = 12;
        style->rayon = 6;
        style->fond = page_couleur_rgba(0.18, 0.70, 0.44, 0.15);
    } else if (strcmp(type, "onglets") == 0) {
        style->espace = 4;
    } else if (strcmp(type, "onglet") == 0) {
        style->marge[0] = 8;
        style->marge[1] = 14;
        style->marge[2] = 8;
        style->marge[3] = 14;
        style->rayon = 6;
    } else if (strcmp(type, "tableau") == 0) {
        style->espace = 0;
        style->taille = 13;
    } else if (strcmp(type, "case") == 0 || strcmp(type, "radio") == 0) {
        style->disposition = PAGE_DISPOSITION_RANGEE;
        style->aligner = PAGE_ALIGNER_CENTRE;
        style->espace = 8;
    } else if (strcmp(type, "progression") == 0 || strcmp(type, "curseur") == 0) {
        style->hauteur = 8;
    } else if (strcmp(type, "graphique") == 0 || strcmp(type, "zone_dessin") == 0) {
        style->a_fond = true;
        style->hauteur = 220;
        style->largeur = -1;
        style->rayon = 8;
        style->fond = page_couleur_rgba(1, 1, 1, 0.03);
    }
}

void page_style_defaut_theme(PageStyleCalcule *style)
{
    style->couleur = page_couleur_rgba(0.90, 0.93, 0.97, 1);
    style->fond = page_couleur_rgba(0, 0, 0, 0);
}

void page_style_heriter(PageStyleCalcule *enfant, const PageStyleCalcule *parent)
{
    enfant->couleur = parent->couleur;
    enfant->police = parent->police;
    enfant->taille = parent->taille;
    enfant->interligne = parent->interligne;
    enfant->gras = parent->gras;
    enfant->italique = parent->italique;
}

/* ------------------------------------------------------------------
 * Application des déclarations
 * ------------------------------------------------------------------ */
static char *resoudre_texte(const char *valeur, PageResolveurTheme resolveur,
                            void *contexte)
{
    if (valeur == NULL) {
        return NULL;
    }
    if (valeur[0] == '@' && resolveur != NULL) {
        const char *resolue = resolveur(contexte, valeur + 1);

        if (resolue != NULL) {
            return page_dupliquer(resolue);
        }
    }
    return page_dupliquer(valeur);
}

static const char *valeur_ou_defaut(PageValeur *valeurs, size_t nombre,
                                    size_t index)
{
    return index < nombre ? page_style_valeur_texte(&valeurs[index]) : NULL;
}

static double nombre_ou_defaut(PageValeur *valeurs, size_t nombre, size_t index,
                               double defaut)
{
    return index < nombre ? page_style_valeur_nombre(&valeurs[index], defaut)
                          : defaut;
}

static bool appliquer_couleur(PageCouleur *cible, const char *texte,
                              PageResolveurTheme resolveur, void *contexte)
{
    char *resolu = resoudre_texte(texte, resolveur, contexte);
    bool ok = false;

    if (resolu != NULL) {
        ok = page_couleur_analyser(resolu, cible);
        free(resolu);
    }
    return ok;
}

bool page_style_appliquer(PageStyleCalcule *style, const char *propriete,
                          PageValeur *valeurs, size_t nombre,
                          PageResolveurTheme resolveur, void *contexte)
{
    double n0 = nombre_ou_defaut(valeurs, nombre, 0, 0);
    const char *s0 = valeur_ou_defaut(valeurs, nombre, 0);
    const char *s1 = valeur_ou_defaut(valeurs, nombre, 1);
    const char *s3 = valeur_ou_defaut(valeurs, nombre, 3);

    if (propriete == NULL || nombre == 0) {
        return false;
    }

    if (strcmp(propriete, "fond") == 0 || strcmp(propriete, "arrière_plan") == 0) {
        if (s0 == NULL) return false;
        if (!appliquer_couleur(&style->fond, s0, resolveur, contexte)) return false;
        style->a_fond = true;
        return true;
    }
    if (strcmp(propriete, "couleur") == 0 || strcmp(propriete, "texte_couleur") == 0) {
        if (s0 == NULL) return false;
        if (!appliquer_couleur(&style->couleur, s0, resolveur, contexte)) return false;
        style->a_couleur = true;
        return true;
    }
    if (strcmp(propriete, "bord_couleur") == 0) {
        if (s0 == NULL) return false;
        if (!appliquer_couleur(&style->bord_couleur, s0, resolveur, contexte)) return false;
        style->a_bord_couleur = true;
        return true;
    }
    if (strcmp(propriete, "bord") == 0) {
        style->bord = n0;
        return true;
    }
    if (strcmp(propriete, "rayon") == 0) {
        style->rayon = n0;
        return true;
    }
    if (strcmp(propriete, "opacité") == 0 || strcmp(propriete, "opacite") == 0) {
        style->opacite = n0 < 0 ? 0 : (n0 > 1 ? 1 : n0);
        return true;
    }
    if (strcmp(propriete, "ombre") == 0) {
        style->ombre_x = nombre_ou_defaut(valeurs, nombre, 0, 0);
        style->ombre_y = nombre_ou_defaut(valeurs, nombre, 1, 4);
        style->ombre_flou = nombre_ou_defaut(valeurs, nombre, 2, 12);
        if (s3 != NULL) {
            appliquer_couleur(&style->ombre_couleur, s3, resolveur, contexte);
        }
        style->a_ombre_couleur = true;
        return true;
    }
    if (strcmp(propriete, "dégradé") == 0 || strcmp(propriete, "degrade") == 0) {
        const char *vers = s1;
        if (vers == NULL) return false;
        if (!appliquer_couleur(&style->fond, s0, resolveur, contexte)) return false;
        if (!appliquer_couleur(&style->degrade_vers, vers, resolveur, contexte)) return false;
        style->a_degrade = true;
        style->a_fond = true;
        return true;
    }
    if (strcmp(propriete, "dégradé_vers") == 0 ||
        strcmp(propriete, "degrade_vers") == 0) {
        if (!appliquer_couleur(&style->degrade_vers, s0, resolveur, contexte)) return false;
        style->a_degrade = true;
        return true;
    }
    if (strcmp(propriete, "dégradé_direction") == 0 ||
        strcmp(propriete, "degrade_direction") == 0) {
        style->degrade_angle = n0;
        return true;
    }
    if (strcmp(propriete, "police") == 0) {
        char *police = resoudre_texte(s0, resolveur, contexte);
        if (police == NULL) return false;
        free(style->police);
        style->police = police;
        return true;
    }
    if (strcmp(propriete, "taille") == 0) {
        style->taille = n0;
        return true;
    }
    if (strcmp(propriete, "interligne") == 0) {
        style->interligne = n0;
        return true;
    }
    if (strcmp(propriete, "gras") == 0) {
        style->gras = nombre > 0 && valeurs[0].genre == PAGE_V_BOOLEEN
                          ? valeurs[0].booleen : true;
        return true;
    }
    if (strcmp(propriete, "italique") == 0) {
        style->italique = true;
        return true;
    }
    if (strcmp(propriete, "souligné") == 0 || strcmp(propriete, "souligne") == 0) {
        style->souligne = true;
        return true;
    }
    if (strcmp(propriete, "majuscules") == 0) {
        style->majuscules = true;
        return true;
    }
    if (strcmp(propriete, "alignement") == 0) {
        if (s0 == NULL) return false;
        if (strcmp(s0, "gauche") == 0 || strcmp(s0, "début") == 0 ||
            strcmp(s0, "debut") == 0) style->alignement = PAGE_ALIGNER_DEBUT;
        else if (strcmp(s0, "centre") == 0 || strcmp(s0, "centré") == 0) style->alignement = PAGE_ALIGNER_CENTRE;
        else if (strcmp(s0, "droite") == 0 || strcmp(s0, "fin") == 0) style->alignement = PAGE_ALIGNER_FIN;
        else return false;
        return true;
    }
    if (strcmp(propriete, "disposition") == 0) {
        if (s0 == NULL) return false;
        if (strcmp(s0, "colonne") == 0) style->disposition = PAGE_DISPOSITION_COLONNE;
        else if (strcmp(s0, "rangée") == 0 || strcmp(s0, "rangee") == 0) style->disposition = PAGE_DISPOSITION_RANGEE;
        else if (strcmp(s0, "grille") == 0) style->disposition = PAGE_DISPOSITION_GRILLE;
        else if (strcmp(s0, "empilé") == 0 || strcmp(s0, "empile") == 0) style->disposition = PAGE_DISPOSITION_EMPILE;
        else if (strcmp(s0, "absolu") == 0) style->disposition = PAGE_DISPOSITION_ABSOLU;
        else return false;
        style->position_absolue = style->disposition == PAGE_DISPOSITION_ABSOLU;
        return true;
    }
    if (strcmp(propriete, "espace") == 0) {
        style->espace = n0;
        return true;
    }
    if (strcmp(propriete, "écart") == 0 || strcmp(propriete, "ecart") == 0) {
        style->ecart = n0;
        style->espace = n0;
        return true;
    }
    if (strcmp(propriete, "marge") == 0) {
        if (nombre == 1) {
            style->marge[0] = style->marge[1] = style->marge[2] = style->marge[3] = n0;
        } else if (nombre == 2) {
            style->marge[0] = style->marge[2] = n0;
            style->marge[1] = style->marge[3] = nombre_ou_defaut(valeurs, nombre, 1, 0);
        } else {
            style->marge[0] = nombre_ou_defaut(valeurs, nombre, 0, 0);
            style->marge[1] = nombre_ou_defaut(valeurs, nombre, 1, 0);
            style->marge[2] = nombre_ou_defaut(valeurs, nombre, 2, 0);
            style->marge[3] = nombre_ou_defaut(valeurs, nombre, 3, 0);
        }
        return true;
    }
    if (strcmp(propriete, "marge_haut") == 0) { style->marge[0] = n0; return true; }
    if (strcmp(propriete, "marge_droite") == 0) { style->marge[1] = n0; return true; }
    if (strcmp(propriete, "marge_bas") == 0) { style->marge[2] = n0; return true; }
    if (strcmp(propriete, "marge_gauche") == 0) { style->marge[3] = n0; return true; }
    if (strcmp(propriete, "largeur") == 0) { style->largeur = n0; return true; }
    if (strcmp(propriete, "hauteur") == 0) { style->hauteur = n0; return true; }
    if (strcmp(propriete, "min_largeur") == 0) { style->min_largeur = n0; return true; }
    if (strcmp(propriete, "max_largeur") == 0) { style->max_largeur = n0; return true; }
    if (strcmp(propriete, "min_hauteur") == 0) { style->min_hauteur = n0; return true; }
    if (strcmp(propriete, "max_hauteur") == 0) { style->max_hauteur = n0; return true; }
    if (strcmp(propriete, "poids") == 0) { style->poids = n0; return true; }
    if (strcmp(propriete, "remplir") == 0) { style->remplir = true; return true; }
    if (strcmp(propriete, "enrouler") == 0) { style->enrouler = true; return true; }
    if (strcmp(propriete, "aligner") == 0) {
        if (s0 == NULL) return false;
        if (strcmp(s0, "début") == 0 || strcmp(s0, "debut") == 0) style->aligner = PAGE_ALIGNER_DEBUT;
        else if (strcmp(s0, "centre") == 0) style->aligner = PAGE_ALIGNER_CENTRE;
        else if (strcmp(s0, "fin") == 0) style->aligner = PAGE_ALIGNER_FIN;
        else if (strcmp(s0, "étiré") == 0 || strcmp(s0, "etire") == 0) style->aligner = PAGE_ALIGNER_ETIRE;
        else return false;
        return true;
    }
    if (strcmp(propriete, "justifier") == 0) {
        if (s0 == NULL) return false;
        if (strcmp(s0, "début") == 0 || strcmp(s0, "debut") == 0) style->justifier = PAGE_JUSTIFIER_DEBUT;
        else if (strcmp(s0, "centre") == 0) style->justifier = PAGE_JUSTIFIER_CENTRE;
        else if (strcmp(s0, "fin") == 0) style->justifier = PAGE_JUSTIFIER_FIN;
        else if (strcmp(s0, "espace") == 0) style->justifier = PAGE_JUSTIFIER_ESPACE;
        else if (strcmp(s0, "entre") == 0) style->justifier = PAGE_JUSTIFIER_ENTRE;
        else return false;
        return true;
    }
    if (strcmp(propriete, "colonnes") == 0) {
        style->colonnes = n0 < 1 ? 1 : (int)n0;
        return true;
    }
    if (strcmp(propriete, "position") == 0) {
        if (s0 != NULL && strcmp(s0, "absolu") != 0) return false;
        style->position_absolue = true;
        style->disposition = PAGE_DISPOSITION_ABSOLU;
        return true;
    }
    if (strcmp(propriete, "x") == 0 || strcmp(propriete, "gauche") == 0) {
        style->x = n0; style->position_absolue = true; return true;
    }
    if (strcmp(propriete, "y") == 0 || strcmp(propriete, "haut") == 0) {
        style->y = n0; style->position_absolue = true; return true;
    }
    if (strcmp(propriete, "visibilité") == 0 || strcmp(propriete, "visibilite") == 0) {
        style->visible = true;
        return true;
    }
    if (strcmp(propriete, "débordement") == 0 || strcmp(propriete, "debordement") == 0) {
        if (s0 != NULL && strcmp(s0, "cacher") == 0) style->couper_texte = true;
        return true;
    }
    if (strcmp(propriete, "hauteur_ligne_min") == 0) {
        style->hauteur_ligne_min = n0;
        return true;
    }
    return false;
}

bool page_style_appliquer_texte(PageStyleCalcule *style, const char *propriete,
                                const char *valeur, PageResolveurTheme resolveur,
                                void *contexte)
{
    PageValeur v;

    memset(&v, 0, sizeof v);
    if (valeur == NULL) {
        return false;
    }
    v.genre = PAGE_V_TEXTE;
    v.texte = (char *)valeur;
    return page_style_appliquer(style, propriete, &v, 1, resolveur, contexte);
}
