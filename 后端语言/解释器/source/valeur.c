/* ============================================================
 * valeur.c —— 值、列表、字典
 *
 * 内存模型：字符串随值拷贝；列表与字典为引用计数对象。
 * ============================================================ */

#include "luciole.h"
#include "grand.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------------
 * 对象
 * ------------------------------------------------------------------ */
typedef struct {
    char *cle;
    Valeur valeur;
} EntreeDico;

struct Objet {
    int references;
    bool est_liste;
    union {
        struct {
            Valeur *elements;
            size_t taille;
            size_t capacite;
        } liste;
        struct {
            EntreeDico *entrees;
            size_t taille;
            size_t capacite;
        } dico;
    } comme;
};

Objet *objet_liste_creer(void)
{
    Objet *o = calloc(1, sizeof *o);

    if (o == NULL) {
        erreur_signaler(ERREUR_MEMOIRE, (Position){NULL, 0, 0},
                        "Mémoire insuffisante pour créer une liste.");
        return NULL;
    }
    o->references = 1;
    o->est_liste = true;
    return o;
}

Objet *objet_dictionnaire_creer(void)
{
    Objet *o = calloc(1, sizeof *o);

    if (o == NULL) {
        erreur_signaler(ERREUR_MEMOIRE, (Position){NULL, 0, 0},
                        "Mémoire insuffisante pour créer un dictionnaire.");
        return NULL;
    }
    o->references = 1;
    o->est_liste = false;
    return o;
}

void objet_retenir(Objet *o)
{
    if (o != NULL) {
        o->references++;
    }
}

void objet_relacher(Objet *o)
{
    if (o == NULL) {
        return;
    }
    if (--o->references > 0) {
        return;
    }

    if (o->est_liste) {
        for (size_t i = 0; i < o->comme.liste.taille; i++) {
            valeur_liberer(&o->comme.liste.elements[i]);
        }
        free(o->comme.liste.elements);
    } else {
        for (size_t i = 0; i < o->comme.dico.taille; i++) {
            free(o->comme.dico.entrees[i].cle);
            valeur_liberer(&o->comme.dico.entrees[i].valeur);
        }
        free(o->comme.dico.entrees);
    }
    free(o);
}

/* ------------------------------------------------------------------
 * 列表
 * ------------------------------------------------------------------ */
size_t liste_taille(Objet *liste)
{
    if (liste == NULL || !liste->est_liste) {
        return 0;
    }
    return liste->comme.liste.taille;
}

Valeur liste_obtenir(Objet *liste, size_t index)
{
    if (liste == NULL || index >= liste->comme.liste.taille) {
        return valeur_rien();
    }
    return valeur_copier(liste->comme.liste.elements[index]);
}

void liste_ajouter(Objet *liste, Valeur v)
{
    if (liste == NULL) {
        valeur_liberer(&v);
        return;
    }
    if (liste->comme.liste.taille == liste->comme.liste.capacite) {
        size_t n = liste->comme.liste.capacite == 0 ? 8
                                                    : liste->comme.liste.capacite * 2;
        Valeur *nouvelles = realloc(liste->comme.liste.elements, n * sizeof *nouvelles);
        if (nouvelles == NULL) {
            valeur_liberer(&v);
            return;
        }
        liste->comme.liste.elements = nouvelles;
        liste->comme.liste.capacite = n;
    }
    liste->comme.liste.elements[liste->comme.liste.taille++] = v;
}

void liste_definir(Objet *liste, size_t index, Valeur v)
{
    if (liste == NULL || index >= liste->comme.liste.taille) {
        valeur_liberer(&v);
        return;
    }
    valeur_liberer(&liste->comme.liste.elements[index]);
    liste->comme.liste.elements[index] = v;
}

Valeur liste_retirer_dernier(Objet *liste)
{
    Valeur v;

    if (liste == NULL || liste->comme.liste.taille == 0) {
        return valeur_rien();
    }
    v = liste->comme.liste.elements[liste->comme.liste.taille - 1];
    liste->comme.liste.taille--;
    return v;
}

void liste_echanger(Objet *liste, size_t i, size_t j)
{
    Valeur tampon;

    if (liste == NULL || i >= liste->comme.liste.taille || j >= liste->comme.liste.taille) {
        return;
    }
    tampon = liste->comme.liste.elements[i];
    liste->comme.liste.elements[i] = liste->comme.liste.elements[j];
    liste->comme.liste.elements[j] = tampon;
}

/* ------------------------------------------------------------------
 * 字典
 * ------------------------------------------------------------------ */
size_t dictionnaire_taille(Objet *dico)
{
    if (dico == NULL || dico->est_liste) {
        return 0;
    }
    return dico->comme.dico.taille;
}

static EntreeDico *dico_trouver(Objet *dico, const char *cle)
{
    for (size_t i = 0; i < dico->comme.dico.taille; i++) {
        if (strcmp(dico->comme.dico.entrees[i].cle, cle) == 0) {
            return &dico->comme.dico.entrees[i];
        }
    }
    return NULL;
}

Valeur *dictionnaire_chercher(Objet *dico, const char *cle)
{
    EntreeDico *e;

    if (dico == NULL || dico->est_liste || cle == NULL) {
        return NULL;
    }
    e = dico_trouver(dico, cle);
    return e ? &e->valeur : NULL;
}

void dictionnaire_definir(Objet *dico, const char *cle, Valeur v)
{
    EntreeDico *e;

    if (dico == NULL || dico->est_liste) {
        valeur_liberer(&v);
        return;
    }

    e = dico_trouver(dico, cle);
    if (e != NULL) {
        valeur_liberer(&e->valeur);
        e->valeur = v;
        return;
    }

    if (dico->comme.dico.taille == dico->comme.dico.capacite) {
        size_t n = dico->comme.dico.capacite == 0 ? 8
                                                  : dico->comme.dico.capacite * 2;
        EntreeDico *nouvelles = realloc(dico->comme.dico.entrees, n * sizeof *nouvelles);
        if (nouvelles == NULL) {
            valeur_liberer(&v);
            return;
        }
        dico->comme.dico.entrees = nouvelles;
        dico->comme.dico.capacite = n;
    }

    e = &dico->comme.dico.entrees[dico->comme.dico.taille++];
    e->cle = strdup(cle);
    e->valeur = v;
}

void dictionnaire_supprimer(Objet *dico, const char *cle)
{
    if (dico == NULL || dico->est_liste) {
        return;
    }
    for (size_t i = 0; i < dico->comme.dico.taille; i++) {
        if (strcmp(dico->comme.dico.entrees[i].cle, cle) == 0) {
            free(dico->comme.dico.entrees[i].cle);
            valeur_liberer(&dico->comme.dico.entrees[i].valeur);
            memmove(&dico->comme.dico.entrees[i],
                    &dico->comme.dico.entrees[i + 1],
                    (dico->comme.dico.taille - i - 1) * sizeof(EntreeDico));
            dico->comme.dico.taille--;
            return;
        }
    }
}

const char *dictionnaire_cle_a(Objet *dico, size_t index)
{
    if (dico == NULL || dico->est_liste || index >= dico->comme.dico.taille) {
        return NULL;
    }
    return dico->comme.dico.entrees[index].cle;
}

Valeur dictionnaire_valeur_a(Objet *dico, size_t index)
{
    if (dico == NULL || dico->est_liste || index >= dico->comme.dico.taille) {
        return valeur_rien();
    }
    return valeur_copier(dico->comme.dico.entrees[index].valeur);
}

/* ------------------------------------------------------------------
 * 值
 * ------------------------------------------------------------------ */
Valeur valeur_rien(void)
{
    Valeur v;

    memset(&v, 0, sizeof v);
    v.type = V_RIEN;
    return v;
}

Valeur valeur_nombre(double n, bool entier)
{
    Valeur v;

    memset(&v, 0, sizeof v);
    v.type = V_NOMBRE;
    v.comme.nombre = n;
    v.comme.texte.entier = entier;
    v.grand = NULL;
    return v;
}

/* Ne prend pas possession du pointeur : l’appelant reste responsable du
 * libéré lorsqu’il n’est pas retenu. */
Valeur valeur_grand(const char *decimal)
{
    Valeur v;

    memset(&v, 0, sizeof v);
    v.type = V_NOMBRE;
    v.comme.texte.entier = true;
    v.comme.nombre = grand_vers_double(decimal);
    if (grand_tient_dans_double(decimal)) {
        v.grand = NULL;
    } else {
        v.grand = grand_copier(decimal);
    }
    return v;
}

Valeur valeur_texte(const char *s, size_t longueur)
{
    Valeur v;

    memset(&v, 0, sizeof v);
    v.type = V_TEXTE;
    v.comme.texte.donnees = malloc(longueur + 1);
    if (v.comme.texte.donnees == NULL) {
        erreur_signaler(ERREUR_MEMOIRE, (Position){NULL, 0, 0},
                        "Mémoire insuffisante pour créer une chaîne.");
        v.type = V_RIEN;
        return v;
    }
    if (longueur > 0 && s != NULL) {
        memcpy(v.comme.texte.donnees, s, longueur);
    }
    v.comme.texte.donnees[longueur] = '\0';
    v.comme.texte.longueur = longueur;
    v.comme.texte.entier = false;
    return v;
}

Valeur valeur_texte_copie(const char *s)
{
    return valeur_texte(s, s ? strlen(s) : 0);
}

Valeur valeur_booleen(bool b)
{
    Valeur v;

    memset(&v, 0, sizeof v);
    v.type = V_BOOLEEN;
    v.comme.booleen = b;
    return v;
}

Valeur valeur_liste(void)
{
    Valeur v;

    memset(&v, 0, sizeof v);
    v.type = V_LISTE;
    v.comme.objet = objet_liste_creer();
    return v;
}

Valeur valeur_dictionnaire(void)
{
    Valeur v;

    memset(&v, 0, sizeof v);
    v.type = V_DICTIONNAIRE;
    v.comme.objet = objet_dictionnaire_creer();
    return v;
}

Valeur valeur_copier(Valeur v)
{
    switch (v.type) {
    case V_NOMBRE:
        if (v.grand != NULL) {
            Valeur c = v;
            c.grand = grand_copier(v.grand);
            return c;
        }
        return v;
    case V_TEXTE:
        return valeur_texte(v.comme.texte.donnees, v.comme.texte.longueur);
    case V_LISTE:
    case V_DICTIONNAIRE:
        objet_retenir(v.comme.objet);
        return v;
    case V_FONCTION:
        fonction_retenir(v.comme.fonction);
        return v;
    default:
        return v;
    }
}

void valeur_liberer(Valeur *v)
{
    if (v == NULL) {
        return;
    }
    if (v->type == V_NOMBRE) {
        free(v->grand);
        v->grand = NULL;
    } else if (v->type == V_TEXTE) {
        free(v->comme.texte.donnees);
        v->comme.texte.donnees = NULL;
    } else if (v->type == V_LISTE || v->type == V_DICTIONNAIRE) {
        objet_relacher(v->comme.objet);
        v->comme.objet = NULL;
    } else if (v->type == V_FONCTION) {
        fonction_relacher(v->comme.fonction);
        v->comme.fonction = NULL;
    }
    v->type = V_RIEN;
}

const char *nom_type_valeur(const Valeur *v)
{
    switch (v->type) {
    case V_RIEN:          return "rien";
    case V_TEXTE:         return "chaîne";
    case V_BOOLEEN:       return "booléen";
    case V_LISTE:         return "liste";
    case V_DICTIONNAIRE:  return "dictionnaire";
    case V_FONCTION:
    case V_NATIVE:        return "fonction";
    case V_NOMBRE:
        return v->comme.texte.entier ? "entier" : "décimal";
    }
    return "valeur inconnue";
}

/* 数字格式化：整数不带小数点，小数保留必要精度。 */
static void nombre_vers_texte(double n, bool entier, char *tampon, size_t taille)
{
    if (entier) {
        snprintf(tampon, taille, "%.0f", n);
        return;
    }
    if (n == floor(n) && fabs(n) < 1e15) {
        snprintf(tampon, taille, "%.1f", n);
        return;
    }
    for (int precision = 1; precision <= 15; precision++) {
        snprintf(tampon, taille, "%.*f", precision, n);
        if (strtod(tampon, NULL) == n) {
            return;
        }
    }
}

void valeur_afficher(FILE *flux, const Valeur *v)
{
    switch (v->type) {
    case V_RIEN:
        fputs("rien", flux);
        break;
    case V_NOMBRE: {
        if (v->grand != NULL) {
            fputs(v->grand, flux);
        } else {
            char tampon[64];
            nombre_vers_texte(v->comme.nombre, v->comme.texte.entier, tampon,
                              sizeof tampon);
            fputs(tampon, flux);
        }
        break;
    }
    case V_TEXTE:
        fputs(v->comme.texte.donnees, flux);
        break;
    case V_BOOLEEN:
        fputs(v->comme.booleen ? "vrai" : "faux", flux);
        break;
    case V_LISTE: {
        fputc('[', flux);
        for (size_t i = 0; i < liste_taille(v->comme.objet); i++) {
            Valeur element = liste_obtenir(v->comme.objet, i);
            if (i > 0) {
                fputs(", ", flux);
            }
            valeur_afficher(flux, &element);
            valeur_liberer(&element);
        }
        fputc(']', flux);
        break;
    }
    case V_DICTIONNAIRE: {
        size_t n = dictionnaire_taille(v->comme.objet);
        fputc('{', flux);
        for (size_t i = 0; i < n; i++) {
            Valeur element = dictionnaire_valeur_a(v->comme.objet, i);
            if (i > 0) {
                fputs(", ", flux);
            }
            fputs(dictionnaire_cle_a(v->comme.objet, i), flux);
            fputs(": ", flux);
            valeur_afficher(flux, &element);
            valeur_liberer(&element);
        }
        fputc('}', flux);
        break;
    }
    case V_FONCTION:
        fputs("<fonction>", flux);
        break;
    case V_NATIVE:
        fprintf(flux, "<fonction prédéfinie %s>", v->comme.native->nom);
        break;
    }
}

bool valeur_egale(const Valeur *a, const Valeur *b)
{
    if (a->type == V_NOMBRE && b->type == V_NOMBRE) {
        if (a->grand != NULL || b->grand != NULL) {
            char ta[64];
            char tb[64];
            const char *sa = a->grand;
            const char *sb = b->grand;

            if (sa == NULL) {
                snprintf(ta, sizeof ta, "%.0f", a->comme.nombre);
                sa = ta;
            }
            if (sb == NULL) {
                snprintf(tb, sizeof tb, "%.0f", b->comme.nombre);
                sb = tb;
            }
            return grand_comparer(sa, sb) == 0;
        }
        return a->comme.nombre == b->comme.nombre;
    }
    if (a->type == V_TEXTE && b->type == V_TEXTE) {
        return a->comme.texte.longueur == b->comme.texte.longueur &&
               memcmp(a->comme.texte.donnees, b->comme.texte.donnees,
                      a->comme.texte.longueur) == 0;
    }
    if (a->type == V_BOOLEEN && b->type == V_BOOLEEN) {
        return a->comme.booleen == b->comme.booleen;
    }
    if (a->type == V_RIEN && b->type == V_RIEN) {
        return true;
    }
    if (a->type == V_LISTE && b->type == V_LISTE) {
        size_t n = liste_taille(a->comme.objet);
        if (n != liste_taille(b->comme.objet)) {
            return false;
        }
        for (size_t i = 0; i < n; i++) {
            Valeur x = liste_obtenir(a->comme.objet, i);
            Valeur y = liste_obtenir(b->comme.objet, i);
            bool egal = valeur_egale(&x, &y);
            valeur_liberer(&x);
            valeur_liberer(&y);
            if (!egal) {
                return false;
            }
        }
        return true;
    }
    return a->comme.objet == b->comme.objet && a->type == b->type;
}

char *valeur_vers_texte(const Valeur *v)
{
    char *tampon = NULL;
    size_t taille = 0;
    FILE *flux = open_memstream(&tampon, &taille);

    if (flux == NULL) {
        return NULL;
    }
    valeur_afficher(flux, v);
    fclose(flux);
    return tampon;
}
