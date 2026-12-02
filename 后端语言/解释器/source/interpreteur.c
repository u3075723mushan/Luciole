/* ============================================================
 * interpreteur.c —— AST 求值
 *
 * 语义约定：
 *   - soit 不可重新赋值，variable 可修改；
 *   - 每个块、每次循环迭代各自成新作用域；
 *   - 条件必须是布尔值；
 *   - et / ou 短路；
 *   - 除法总是产生小数，除数为 0 报错。
 * ============================================================ */

#include "interpreteur.h"

#include "analyseur.h"
#include "lexeur.h"
#include "grand.h"
#include "primitives.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define PROFONDEUR_MAX 500

/* ------------------------------------------------------------------
 * 环境
 * ------------------------------------------------------------------ */
typedef struct Emplacement {
    char *nom;
    Valeur valeur;
    bool mutable_;
    struct Emplacement *suivant;
} Emplacement;

struct Environnement {
    Emplacement *emplacements;
    Environnement *parent;
    int refs;      /* références : blocs actifs + fonctions qui capturent */
    bool detruit;  /* environnement en cours de démontage (fermeture) */
};

struct Fonction {
    char **parametres;
    size_t nombre_parametres;
    Instruction **corps;
    size_t nombre_corps;
    Environnement *portee;
    char *nom;
    int refs;      /* références de la valeur fonction */
};

typedef struct Retour {
    Valeur valeur;
} Retour;

static Environnement *g_global = NULL;
static int g_profondeur = 0;
static bool g_retour_actif = false;
static Valeur g_valeur_retour;
static Position g_position_retour;

static Environnement *environnement_creer(Environnement *parent)
{
    Environnement *e = calloc(1, sizeof *e);

    if (e == NULL) {
        erreur_signaler(ERREUR_MEMOIRE, (Position){NULL, 0, 0},
                        "Mémoire insuffisante pour créer une portée.");
        return NULL;
    }
    e->parent = parent;
    e->refs = 1;
    if (parent != NULL) {
        parent->refs++;
    }
    return e;
}

static void environnement_retenir(Environnement *e)
{
    if (e != NULL) {
        e->refs++;
    }
}

/* Libère une référence. Le cadre et son parent ne sont réellement libérés
 * que lorsque plus personne ne les référence : une fonction qui capture
 * une portée la maintient en vie après le retour de son bloc. */
static void environnement_liberer(Environnement *e)
{
    Emplacement *courant;
    Environnement *parent;

    if (e == NULL) {
        return;
    }
    if (e->detruit) {
        if (e->refs > 0) {
            e->refs--;
        }
        return;
    }
    if (e->refs > 1) {
        e->refs--;
        return;
    }

    e->refs = 0;
    e->detruit = true;
    courant = e->emplacements;
    e->emplacements = NULL;
    while (courant != NULL) {
        Emplacement *suivant = courant->suivant;
        free(courant->nom);
        valeur_liberer(&courant->valeur);
        free(courant);
        courant = suivant;
    }
    parent = e->parent;
    e->parent = NULL;
    free(e);
    environnement_liberer(parent);
}

void fonction_retenir(Fonction *f)
{
    if (f != NULL) {
        f->refs++;
    }
}

void fonction_relacher(Fonction *f)
{
    if (f == NULL) {
        return;
    }
    if (--f->refs > 0) {
        return;
    }
    for (size_t i = 0; i < f->nombre_parametres; i++) {
        free(f->parametres[i]);
    }
    free(f->parametres);
    instructions_liberer(f->corps, f->nombre_corps);
    free(f->nom);
    {
        Environnement *portee = f->portee;
        free(f);
        environnement_liberer(portee);
    }
}

static Emplacement *environnement_localiser(Environnement *e, const char *nom)
{
    for (Environnement *courant = e; courant != NULL; courant = courant->parent) {
        for (Emplacement *emp = courant->emplacements; emp != NULL; emp = emp->suivant) {
            if (strcmp(emp->nom, nom) == 0) {
                return emp;
            }
        }
    }
    return NULL;
}

static bool environnement_definir(Environnement *e, const char *nom,
                                  Valeur v, bool mutable_, Position pos)
{
    Emplacement *emp;

    for (emp = e->emplacements; emp != NULL; emp = emp->suivant) {
        if (strcmp(emp->nom, nom) == 0) {
            valeur_liberer(&v);
            erreur_signaler(ERREUR_LIAISON, pos,
                            "Le nom « %s » est déjà déclaré dans cette portée. "
                            "Choisissez un autre nom ou utilisez une affectation « = » "
                            "pour modifier la valeur existante.", nom);
            return false;
        }
    }

    emp = calloc(1, sizeof *emp);
    if (emp == NULL) {
        valeur_liberer(&v);
        erreur_signaler(ERREUR_MEMOIRE, pos, "Mémoire insuffisante.");
        return false;
    }
    emp->nom = strdup(nom);
    emp->valeur = v;
    emp->mutable_ = mutable_;
    emp->suivant = e->emplacements;
    e->emplacements = emp;
    return true;
}

static bool environnement_lier(Environnement *e, const char *nom,
                               Valeur v, Position pos)
{
    Emplacement *emp = environnement_localiser(e, nom);

    if (emp == NULL) {
        valeur_liberer(&v);
        erreur_signaler(ERREUR_NOM, pos,
                        "Le nom « %s » n’est pas défini. Déclarez-le avec « soit » "
                        "ou « variable » avant de l’utiliser.", nom);
        return false;
    }
    if (!emp->mutable_) {
        valeur_liberer(&v);
        erreur_signaler(ERREUR_LIAISON, pos,
                        "Impossible de modifier « %s » : cette liaison a été "
                        "déclarée avec « soit » et n’est pas réassignable. "
                        "Utilisez « variable » pour une liaison modifiable.", nom);
        return false;
    }
    valeur_liberer(&emp->valeur);
    emp->valeur = v;
    return true;
}

/* ------------------------------------------------------------------
 * 求值前向声明
 * ------------------------------------------------------------------ */
static bool executer_bloc(Instruction **instructions, size_t nombre, Environnement *e);
static bool evaluer(Noeud *n, Environnement *e, Valeur *sortie);
static bool interpreter_appel(Noeud *noeud, Environnement *e, Valeur *sortie);

bool environnement_definir_global(const char *nom, Valeur v, bool mutable_)
{
    return environnement_definir(g_global, nom, v, mutable_, (Position){NULL, 1, 1});
}

Environnement *environnement_global(void)
{
    return g_global;
}

/* ------------------------------------------------------------------
 * 类型辅助
 * ------------------------------------------------------------------ */
static bool est_nombre(Valeur *v)
{
    return v->type == V_NOMBRE;
}

/* 取整数的十进制文本；调用者只在 entier 为真时使用。 */
static const char *decimal_de(Valeur *v, char *tampon, size_t taille)
{
    if (v->grand != NULL) {
        return v->grand;
    }
    snprintf(tampon, taille, "%.0f", v->comme.nombre);
    return tampon;
}

/* 两个整数中至少一个是大整数时，走精确路径。 */
static bool exige_grand(Valeur *a, Valeur *b)
{
    return a->grand != NULL || b->grand != NULL;
}

/* 返回 true 表示值确实是布尔；布尔结果写入 *resultat。 */
static bool exiger_booleen(Valeur *v, Position pos, const char *contexte,
                           bool *resultat)
{
    if (v->type != V_BOOLEEN) {
        char *texte = valeur_vers_texte(v);
        erreur_signaler(ERREUR_TYPE, pos,
                        "Une condition%s doit être un booléen (vrai ou faux), mais "
                        "elle vaut %s : %s. Utilisez une comparaison explicite.",
                        contexte && *contexte ? contexte : "",
                        nom_type_valeur(v), texte ? texte : "?");
        free(texte);
        return false;
    }
    *resultat = v->comme.booleen;
    return true;
}

/* ------------------------------------------------------------------
 * 运算符
 * ------------------------------------------------------------------ */
static bool comparer_ordre(const char *operateur, Valeur *g, Valeur *d,
                           Position pos, bool *resultat)
{
    if (est_nombre(g) && est_nombre(d)) {
        double a = g->comme.nombre;
        double b = d->comme.nombre;

        if (g->comme.texte.entier && d->comme.texte.entier && exige_grand(g, d)) {
            char ta[64];
            char tb[64];
            int cmp = grand_comparer(decimal_de(g, ta, sizeof ta),
                                     decimal_de(d, tb, sizeof tb));
            if (strcmp(operateur, "<") == 0) *resultat = cmp < 0;
            else if (strcmp(operateur, "<=") == 0) *resultat = cmp <= 0;
            else if (strcmp(operateur, ">") == 0) *resultat = cmp > 0;
            else *resultat = cmp >= 0;
            return true;
        }

        if (strcmp(operateur, "<") == 0)  *resultat = a < b;
        else if (strcmp(operateur, "<=") == 0) *resultat = a <= b;
        else if (strcmp(operateur, ">") == 0)  *resultat = a > b;
        else *resultat = a >= b;
        return true;
    }
    if (g->type == V_TEXTE && d->type == V_TEXTE) {
        int cmp = strcmp(g->comme.texte.donnees, d->comme.texte.donnees);
        if (strcmp(operateur, "<") == 0)  *resultat = cmp < 0;
        else if (strcmp(operateur, "<=") == 0) *resultat = cmp <= 0;
        else if (strcmp(operateur, ">") == 0)  *resultat = cmp > 0;
        else *resultat = cmp >= 0;
        return true;
    }
    erreur_signaler(ERREUR_TYPE, pos,
                    "La comparaison « %s » n’est pas définie entre %s et %s. "
                    "Seuls deux nombres ou deux chaînes peuvent être comparés "
                    "avec un ordre.", operateur, nom_type_valeur(g), nom_type_valeur(d));
    return false;
}

static bool executer_binaire(Noeud *n, Environnement *e, Valeur *sortie)
{
    const char *op = n->comme.binaire.operateur;
    Valeur gauche = valeur_rien();
    Valeur droite = valeur_rien();
    bool ok = true;

    /* 短路求值 */
    if (strcmp(op, "et") == 0 || strcmp(op, "ou") == 0) {
        bool eg, ed;

        if (!evaluer(n->comme.binaire.gauche, e, &gauche)) {
            return false;
        }
        if (gauche.type != V_BOOLEEN) {
            erreur_signaler(ERREUR_TYPE, n->comme.binaire.gauche->position,
                            "L’opérande gauche de « %s » doit être un booléen, mais "
                            "il vaut %s.", op, nom_type_valeur(&gauche));
            valeur_liberer(&gauche);
            return false;
        }
        eg = gauche.comme.booleen;
        valeur_liberer(&gauche);

        if ((strcmp(op, "et") == 0 && !eg) || (strcmp(op, "ou") == 0 && eg)) {
            *sortie = valeur_booleen(eg);
            return true;
        }
        if (!evaluer(n->comme.binaire.droite, e, &droite)) {
            return false;
        }
        if (droite.type != V_BOOLEEN) {
            erreur_signaler(ERREUR_TYPE, n->comme.binaire.droite->position,
                            "L’opérande droit de « %s » doit être un booléen, mais "
                            "il vaut %s.", op, nom_type_valeur(&droite));
            valeur_liberer(&droite);
            return false;
        }
        ed = droite.comme.booleen;
        valeur_liberer(&droite);
        *sortie = valeur_booleen(ed);
        return true;
    }

    if (!evaluer(n->comme.binaire.gauche, e, &gauche)) {
        return false;
    }
    if (!evaluer(n->comme.binaire.droite, e, &droite)) {
        valeur_liberer(&gauche);
        return false;
    }

    if (strcmp(op, "==") == 0) {
        *sortie = valeur_booleen(valeur_egale(&gauche, &droite));
    } else if (strcmp(op, "!=") == 0) {
        *sortie = valeur_booleen(!valeur_egale(&gauche, &droite));
    } else if (strcmp(op, "<") == 0 || strcmp(op, "<=") == 0 ||
               strcmp(op, ">") == 0 || strcmp(op, ">=") == 0) {
        bool r = false;
        ok = comparer_ordre(op, &gauche, &droite, n->position, &r);
        if (ok) {
            *sortie = valeur_booleen(r);
        }
    } else if (strcmp(op, "+") == 0) {
        if (est_nombre(&gauche) && est_nombre(&droite)) {
            bool entier = gauche.comme.texte.entier && droite.comme.texte.entier;
            if (entier && exige_grand(&gauche, &droite)) {
                char ta[64];
                char tb[64];
                char *somme = grand_addition(decimal_de(&gauche, ta, sizeof ta),
                                             decimal_de(&droite, tb, sizeof tb));
                *sortie = valeur_grand(somme);
                free(somme);
            } else {
                *sortie = valeur_nombre(gauche.comme.nombre + droite.comme.nombre,
                                        entier);
            }
        } else if (gauche.type == V_TEXTE && droite.type == V_TEXTE) {
            size_t total = gauche.comme.texte.longueur + droite.comme.texte.longueur;
            char *tampon = malloc(total + 1);
            if (tampon == NULL) {
                erreur_signaler(ERREUR_MEMOIRE, n->position, "Mémoire insuffisante.");
                ok = false;
            } else {
                memcpy(tampon, gauche.comme.texte.donnees, gauche.comme.texte.longueur);
                memcpy(tampon + gauche.comme.texte.longueur,
                       droite.comme.texte.donnees, droite.comme.texte.longueur);
                tampon[total] = '\0';
                *sortie = valeur_texte(tampon, total);
                free(tampon);
            }
        } else if (gauche.type == V_LISTE && droite.type == V_LISTE) {
            Valeur liste = valeur_liste();
            for (size_t i = 0; i < liste_taille(gauche.comme.objet); i++) {
                liste_ajouter(liste.comme.objet, liste_obtenir(gauche.comme.objet, i));
            }
            for (size_t i = 0; i < liste_taille(droite.comme.objet); i++) {
                liste_ajouter(liste.comme.objet, liste_obtenir(droite.comme.objet, i));
            }
            *sortie = liste;
        } else {
            erreur_signaler(ERREUR_TYPE, n->position,
                            "L’opérateur « + » attend deux nombres, deux chaînes ou "
                            "deux listes du même type, mais reçoit %s et %s. "
                            "Convertissez explicitement avec « en_texte » ou "
                            "« en_entier ».", nom_type_valeur(&gauche),
                            nom_type_valeur(&droite));
            ok = false;
        }
    } else if (strcmp(op, "-") == 0 || strcmp(op, "*") == 0) {
        if (!est_nombre(&gauche) || !est_nombre(&droite)) {
            erreur_signaler(ERREUR_TYPE, n->position,
                            "L’opérateur « %s » attend deux nombres, mais reçoit "
                            "%s et %s.", op, nom_type_valeur(&gauche),
                            nom_type_valeur(&droite));
            ok = false;
        } else if (gauche.comme.texte.entier && droite.comme.texte.entier &&
                   exige_grand(&gauche, &droite)) {
            char ta[64];
            char tb[64];
            char *r = strcmp(op, "-") == 0
                          ? grand_soustraction(decimal_de(&gauche, ta, sizeof ta),
                                               decimal_de(&droite, tb, sizeof tb))
                          : grand_multiplication(decimal_de(&gauche, ta, sizeof ta),
                                                 decimal_de(&droite, tb, sizeof tb));
            *sortie = valeur_grand(r);
            free(r);
        } else {
            bool entier = gauche.comme.texte.entier && droite.comme.texte.entier;
            double r = strcmp(op, "-") == 0
                           ? gauche.comme.nombre - droite.comme.nombre
                           : gauche.comme.nombre * droite.comme.nombre;
            *sortie = valeur_nombre(r, entier);
        }
    } else if (strcmp(op, "/") == 0) {
        if (!est_nombre(&gauche) || !est_nombre(&droite)) {
            erreur_signaler(ERREUR_TYPE, n->position,
                            "L’opérateur « / » attend deux nombres, mais reçoit "
                            "%s et %s.", nom_type_valeur(&gauche),
                            nom_type_valeur(&droite));
            ok = false;
        } else if (droite.comme.nombre == 0.0) {
            erreur_signaler(ERREUR_VALEUR, n->position,
                            "Division par zéro : le diviseur de « / » ne peut pas "
                            "être égal à 0.");
            ok = false;
        } else {
            *sortie = valeur_nombre(gauche.comme.nombre / droite.comme.nombre, false);
        }
    } else {
        erreur_signaler(ERREUR_EXECUTION, n->position,
                        "Opérateur binaire inconnu « %s ».", op);
        ok = false;
    }

    valeur_liberer(&gauche);
    valeur_liberer(&droite);
    return ok;
}

/* ------------------------------------------------------------------
 * 表达式
 * ------------------------------------------------------------------ */
static bool evaluer_index(Noeud *n, Environnement *e, Valeur *sortie)
{
    Valeur objet = valeur_rien();
    Valeur indice = valeur_rien();
    bool ok = false;

    if (!evaluer(n->comme.index.objet, e, &objet)) {
        return false;
    }

    if (objet.type == V_DICTIONNAIRE) {
        char *cle;
        Valeur *trouvee;

        if (!evaluer(n->comme.index.indice, e, &indice)) {
            valeur_liberer(&objet);
            return false;
        }
        if (indice.type == V_TEXTE || indice.type == V_NOMBRE) {
            cle = valeur_vers_texte(&indice);
            if (cle == NULL) {
                erreur_signaler(ERREUR_MEMOIRE, n->position,
                                "Mémoire insuffisante pour une clé de dictionnaire.");
                valeur_liberer(&objet);
                valeur_liberer(&indice);
                return false;
            }
        } else {
            erreur_signaler(ERREUR_TYPE, n->position,
                            "Une clé de dictionnaire doit être une chaîne ou un "
                            "nombre, mais reçoit %s.", nom_type_valeur(&indice));
            valeur_liberer(&objet);
            valeur_liberer(&indice);
            return false;
        }
        trouvee = dictionnaire_chercher(objet.comme.objet, cle);
        if (trouvee == NULL) {
            erreur_signaler(ERREUR_VALEUR, n->position,
                            "La clé « %s » est absente du dictionnaire. Testez sa "
                            "présence avec « a_clé » ou utilisez « obtenir » avec "
                            "une valeur par défaut.", cle);
        } else {
            *sortie = valeur_copier(*trouvee);
            ok = true;
        }
        free(cle);
        valeur_liberer(&objet);
        valeur_liberer(&indice);
        return ok;
    }

    if (!evaluer(n->comme.index.indice, e, &indice)) {
        valeur_liberer(&objet);
        return false;
    }
    if (indice.type != V_NOMBRE || !indice.comme.texte.entier) {
        erreur_signaler(ERREUR_TYPE, n->position,
                        "Un indice doit être un entier, mais reçoit %s.",
                        nom_type_valeur(&indice));
        valeur_liberer(&objet);
        valeur_liberer(&indice);
        return false;
    }

    if (objet.type == V_LISTE) {
        long i = (long)indice.comme.nombre;
        long taille = (long)liste_taille(objet.comme.objet);
        if (i < 0 || i >= taille) {
            erreur_signaler(ERREUR_VALEUR, n->position,
                            "L’indice %ld est hors limites : la longueur est %ld "
                            "et les indices valides vont de 0 à %ld.", i, taille,
                            taille - 1);
        } else {
            *sortie = liste_obtenir(objet.comme.objet, (size_t)i);
            ok = true;
        }
    } else if (objet.type == V_TEXTE) {
        long i = (long)indice.comme.nombre;
        size_t longueur = utf8_longueur(objet.comme.texte.donnees);
        if (i < 0 || (size_t)i >= longueur) {
            erreur_signaler(ERREUR_VALEUR, n->position,
                            "L’indice %ld est hors limites : la longueur est %zu.",
                            i, longueur);
        } else {
            size_t debut = utf8_octets(objet.comme.texte.donnees, (size_t)i);
            size_t fin = utf8_octets(objet.comme.texte.donnees, (size_t)i + 1);
            *sortie = valeur_texte(objet.comme.texte.donnees + debut, fin - debut);
            ok = true;
        }
    } else {
        erreur_signaler(ERREUR_TYPE, n->position,
                        "Seules les listes et les chaînes peuvent être indexées, "
                        "mais l’expression vaut %s.", nom_type_valeur(&objet));
    }

    valeur_liberer(&objet);
    valeur_liberer(&indice);
    return ok;
}

static bool evaluer(Noeud *n, Environnement *e, Valeur *sortie)
{
    if (n == NULL) {
        return false;
    }

    switch (n->type) {
    case N_LITTERAL:
        *sortie = valeur_copier(n->comme.litteral.valeur);
        return true;

    case N_NOM: {
        Emplacement *emp = environnement_localiser(e, n->comme.nom.nom);
        if (emp == NULL) {
            erreur_signaler(ERREUR_NOM, n->position,
                            "Le nom « %s » n’est pas défini. Déclarez-le avec "
                            "« soit » ou « variable » avant de l’utiliser.",
                            n->comme.nom.nom);
            return false;
        }
        *sortie = valeur_copier(emp->valeur);
        return true;
    }

    case N_LISTE: {
        Valeur liste = valeur_liste();
        for (size_t i = 0; i < n->comme.liste.nombre; i++) {
            Valeur element = valeur_rien();
            if (!evaluer(n->comme.liste.elements[i], e, &element)) {
                valeur_liberer(&liste);
                return false;
            }
            liste_ajouter(liste.comme.objet, element);
        }
        *sortie = liste;
        return true;
    }

    case N_DICTIONNAIRE: {
        Valeur dico = valeur_dictionnaire();
        for (size_t i = 0; i < n->comme.dictionnaire.nombre; i++) {
            Valeur cle = valeur_rien();
            Valeur valeur = valeur_rien();
            char *texte_cle;

            if (!evaluer(n->comme.dictionnaire.cles[i], e, &cle)) {
                valeur_liberer(&dico);
                return false;
            }
            if (cle.type == V_TEXTE || cle.type == V_NOMBRE) {
                texte_cle = valeur_vers_texte(&cle);
                if (texte_cle == NULL) {
                    erreur_signaler(ERREUR_MEMOIRE, n->position,
                                    "Mémoire insuffisante pour une clé de dictionnaire.");
                    valeur_liberer(&cle);
                    valeur_liberer(&dico);
                    return false;
                }
            } else {
                erreur_signaler(ERREUR_TYPE, n->position,
                                "Une clé de dictionnaire doit être une chaîne ou un "
                                "nombre, mais reçoit %s.", nom_type_valeur(&cle));
                valeur_liberer(&cle);
                valeur_liberer(&dico);
                return false;
            }
            valeur_liberer(&cle);
            if (!evaluer(n->comme.dictionnaire.valeurs[i], e, &valeur)) {
                free(texte_cle);
                valeur_liberer(&dico);
                return false;
            }
            dictionnaire_definir(dico.comme.objet, texte_cle, valeur);
            free(texte_cle);
        }
        *sortie = dico;
        return true;
    }

    case N_UNAIRE: {
        Valeur operande = valeur_rien();

        if (!evaluer(n->comme.unaire.operande, e, &operande)) {
            return false;
        }
        if (strcmp(n->comme.unaire.operateur, "non") == 0) {
            bool v = false;
            if (!exiger_booleen(&operande, n->comme.unaire.operande->position,
                                " (opérande de non)", &v)) {
                valeur_liberer(&operande);
                return false;
            }
            valeur_liberer(&operande);
            *sortie = valeur_booleen(!v);
            return true;
        }
        if (strcmp(n->comme.unaire.operateur, "-") == 0) {
            if (!est_nombre(&operande)) {
                erreur_signaler(ERREUR_TYPE, n->position,
                                "L’opérateur « - » attend un entier ou un décimal, "
                                "mais reçoit %s.", nom_type_valeur(&operande));
                valeur_liberer(&operande);
                return false;
            }
            if (operande.comme.texte.entier && operande.grand != NULL) {
                char *neg = grand_negation(operande.grand);
                *sortie = valeur_grand(neg);
                free(neg);
            } else {
                *sortie = valeur_nombre(-operande.comme.nombre,
                                        operande.comme.texte.entier);
            }
            valeur_liberer(&operande);
            return true;
        }
        valeur_liberer(&operande);
        erreur_signaler(ERREUR_EXECUTION, n->position,
                        "Opérateur unaire inconnu « %s ».", n->comme.unaire.operateur);
        return false;
    }

    case N_BINAIRE:
        return executer_binaire(n, e, sortie);

    case N_APPEL:
        return interpreter_appel(n, e, sortie);

    case N_INDEX:
        return evaluer_index(n, e, sortie);

    case N_FONCTION_ANONYME: {
        Fonction *f = calloc(1, sizeof *f);
        if (f == NULL) {
            erreur_signaler(ERREUR_MEMOIRE, n->position, "Mémoire insuffisante.");
            return false;
        }
        f->nombre_parametres = n->comme.fonction_anonyme.nombre_parametres;
        f->parametres = calloc(f->nombre_parametres ? f->nombre_parametres : 1, sizeof(char *));
        for (size_t k = 0; k < f->nombre_parametres; k++) {
            f->parametres[k] = strdup(n->comme.fonction_anonyme.parametres[k]);
        }
        f->corps = instructions_copier(n->comme.fonction_anonyme.corps,
                                       n->comme.fonction_anonyme.nombre_corps);
        f->nombre_corps = n->comme.fonction_anonyme.nombre_corps;
        f->refs = 1;
        f->portee = e;
        environnement_retenir(e);
        f->nom = strdup("<anonyme>");

        memset(sortie, 0, sizeof *sortie);
        sortie->type = V_FONCTION;
        sortie->comme.fonction = (Fonction *)f;
        return true;
    }
    }

    erreur_signaler(ERREUR_EXECUTION, n->position, "Nœud inconnu.");
    return false;
}

/* ------------------------------------------------------------------
 * 调用
 * ------------------------------------------------------------------ */
static bool appeler_et_retourner(Valeur fonction, Valeur *arguments, int nombre,
                                 Position pos, Valeur *sortie);

static bool interpreter_appel(Noeud *n, Environnement *e, Valeur *sortie)
{
    Valeur fonction = valeur_rien();
    Valeur *arguments = NULL;
    int nombre = (int)n->comme.appel.nombre;
    bool ok;

    if (!evaluer(n->comme.appel.fonction, e, &fonction)) {
        return false;
    }

    if (nombre > 0) {
        arguments = calloc((size_t)nombre, sizeof *arguments);
        if (arguments == NULL) {
            erreur_signaler(ERREUR_MEMOIRE, n->position, "Mémoire insuffisante.");
            valeur_liberer(&fonction);
            return false;
        }
    }
    for (int i = 0; i < nombre; i++) {
        arguments[i] = valeur_rien();
        if (!evaluer(n->comme.appel.arguments[i], e, &arguments[i])) {
            for (int k = 0; k <= i; k++) {
                valeur_liberer(&arguments[k]);
            }
            free(arguments);
            valeur_liberer(&fonction);
            return false;
        }
    }

    ok = appeler_et_retourner(fonction, arguments, nombre, n->position, sortie);

    for (int i = 0; i < nombre; i++) {
        valeur_liberer(&arguments[i]);
    }
    free(arguments);
    valeur_liberer(&fonction);
    return ok;
}

/* 实际的调用分派：结果放入 *sortie。 */
static bool appeler_et_retourner(Valeur fonction, Valeur *arguments, int nombre,
                                 Position pos, Valeur *sortie)
{
    if (fonction.type == V_NATIVE) {
        const Native *native = fonction.comme.native;

        if (native->arite >= 0 && nombre != native->arite) {
            /* Accord du message : « 1 argument » mais
             * « 2 arguments ». */
            erreur_signaler(ERREUR_EXECUTION, pos,
                            native->arite < 2
                                ? "La fonction « %s » attend %d argument, mais "
                                  "en reçoit %d."
                                : "La fonction « %s » attend %d arguments, mais "
                                  "en reçoit %d.",
                            native->nom, native->arite, nombre);
            return false;
        }
        if (native->arite < 0 &&
            (nombre < native->arite_min || nombre > native->arite_max)) {
            erreur_signaler(ERREUR_EXECUTION, pos,
                            "La fonction « %s » attend entre %d et %d arguments, "
                            "mais en reçoit %d.", native->nom, native->arite_min,
                            native->arite_max, nombre);
            return false;
        }
        *sortie = native->appel(arguments, nombre, pos);
        return !erreur_presente();
    }

    if (fonction.type == V_FONCTION) {
        Fonction *f = (Fonction *)fonction.comme.fonction;
        Environnement *portee;

        if ((size_t)nombre != f->nombre_parametres) {
            erreur_signaler(ERREUR_EXECUTION, pos,
                            "La fonction « %s » attend %zu argument(s), mais en "
                            "reçoit %d.", f->nom, f->nombre_parametres, nombre);
            return false;
        }
        if (g_profondeur >= PROFONDEUR_MAX) {
            erreur_signaler(ERREUR_EXECUTION, pos,
                            "La profondeur d’appel maximale (%d) est atteinte. "
                            "Vérifiez le cas d’arrêt de votre fonction récursive.",
                            PROFONDEUR_MAX);
            return false;
        }

        portee = environnement_creer(f->portee);
        if (portee == NULL) {
            return false;
        }
        for (size_t i = 0; i < f->nombre_parametres; i++) {
            if (!environnement_definir(portee, f->parametres[i],
                                       valeur_copier(arguments[i]), true, pos)) {
                environnement_liberer(portee);
                return false;
            }
        }

        g_profondeur++;
        g_retour_actif = false;
        if (!executer_bloc(f->corps, f->nombre_corps, portee)) {
            g_profondeur--;
            environnement_liberer(portee);
            return false;
        }
        g_profondeur--;

        if (g_retour_actif) {
            g_retour_actif = false;
            *sortie = g_valeur_retour;
            g_valeur_retour = valeur_rien();
        } else {
            *sortie = valeur_rien();
        }
        environnement_liberer(portee);
        return true;
    }

    erreur_signaler(ERREUR_TYPE, pos,
                    "La valeur appelée n’est pas une fonction, mais %s.",
                    nom_type_valeur(&fonction));
    return false;
}

Valeur interpreter_appeler_valeur(Valeur fonction, Valeur *arguments, int nombre,
                                  Position pos)
{
    Valeur resultat = valeur_rien();

    if (!appeler_et_retourner(fonction, arguments, nombre, pos, &resultat)) {
        valeur_liberer(&resultat);
        resultat = valeur_rien();
    }
    return resultat;
}

/* ------------------------------------------------------------------
 * 指令
 * ------------------------------------------------------------------ */
static bool affecter_index(Noeud *cible, Valeur valeur, Environnement *e)
{
    Valeur objet = valeur_rien();
    Valeur indice = valeur_rien();
    bool ok = false;

    if (!evaluer(cible->comme.index.objet, e, &objet)) {
        valeur_liberer(&valeur);
        return false;
    }
    if (!evaluer(cible->comme.index.indice, e, &indice)) {
        valeur_liberer(&objet);
        valeur_liberer(&valeur);
        return false;
    }

    if (objet.type == V_DICTIONNAIRE) {
        char *cle;
        if (indice.type == V_TEXTE || indice.type == V_NOMBRE) {
            cle = valeur_vers_texte(&indice);
            if (cle == NULL) {
                erreur_signaler(ERREUR_MEMOIRE, cible->position,
                                "Mémoire insuffisante pour une clé de dictionnaire.");
                valeur_liberer(&objet);
                valeur_liberer(&indice);
                valeur_liberer(&valeur);
                return false;
            }
        } else {
            erreur_signaler(ERREUR_TYPE, cible->position,
                            "Une clé de dictionnaire doit être une chaîne ou un "
                            "nombre, mais reçoit %s.", nom_type_valeur(&indice));
            valeur_liberer(&objet);
            valeur_liberer(&indice);
            valeur_liberer(&valeur);
            return false;
        }
        dictionnaire_definir(objet.comme.objet, cle, valeur);
        free(cle);
        ok = true;
    } else if (objet.type == V_LISTE) {
        long i = (long)indice.comme.nombre;
        if (indice.type != V_NOMBRE || !indice.comme.texte.entier) {
            erreur_signaler(ERREUR_TYPE, cible->position,
                            "Un indice de liste doit être un entier.");
            valeur_liberer(&valeur);
        } else if (i < 0 || (size_t)i >= liste_taille(objet.comme.objet)) {
            erreur_signaler(ERREUR_VALEUR, cible->position,
                            "L’indice %ld est hors limites : la longueur est %zu.",
                            i, liste_taille(objet.comme.objet));
            valeur_liberer(&valeur);
        } else {
            liste_definir(objet.comme.objet, (size_t)i, valeur);
            ok = true;
        }
    } else {
        erreur_signaler(ERREUR_TYPE, cible->position,
                        "Seuls les listes et les dictionnaires acceptent une "
                        "affectation indexée, mais la cible vaut %s.",
                        nom_type_valeur(&objet));
        valeur_liberer(&valeur);
    }

    valeur_liberer(&objet);
    valeur_liberer(&indice);
    return ok;
}

static bool executer_instruction(Instruction *i, Environnement *e)
{
    switch (i->type) {
    case I_EXPRESSION: {
        Valeur v = valeur_rien();
        if (!evaluer(i->comme.expression.expression, e, &v)) {
            return false;
        }
        valeur_liberer(&v);
        return true;
    }

    case I_DECLARATION: {
        Valeur v = valeur_rien();
        if (!evaluer(i->comme.declaration.expression, e, &v)) {
            return false;
        }
        return environnement_definir(e, i->comme.declaration.nom, v,
                                     i->comme.declaration.mutable_, i->position);
    }

    case I_AFFECTATION: {
        Valeur v = valeur_rien();
        if (!evaluer(i->comme.affectation.expression, e, &v)) {
            return false;
        }
        if (i->comme.affectation.cible->type == N_NOM) {
            return environnement_lier(e, i->comme.affectation.cible->comme.nom.nom,
                                      v, i->position);
        }
        return affecter_index(i->comme.affectation.cible, v, e);
    }

    case I_SI: {
        Valeur condition = valeur_rien();
        Environnement *portee;
        bool resultat;

        if (!evaluer(i->comme.si.condition, e, &condition)) {
            return false;
        }
        if (!exiger_booleen(&condition, i->comme.si.condition->position,
                            " (condition du si)", &resultat)) {
            valeur_liberer(&condition);
            return false;
        }
        valeur_liberer(&condition);

        portee = environnement_creer(e);
        if (portee == NULL) {
            return false;
        }
        if (resultat) {
            if (!executer_bloc(i->comme.si.alors, i->comme.si.nombre_alors, portee)) {
                environnement_liberer(portee);
                return false;
            }
        } else {
            if (!executer_bloc(i->comme.si.sinon, i->comme.si.nombre_sinon, portee)) {
                environnement_liberer(portee);
                return false;
            }
        }
        environnement_liberer(portee);
        return true;
    }

    case I_TANT_QUE: {
        for (;;) {
            Valeur condition = valeur_rien();
            Environnement *portee;

            if (!evaluer(i->comme.tant_que.condition, e, &condition)) {
                return false;
            }
            {
                bool continuer = false;
                if (!exiger_booleen(&condition,
                                    i->comme.tant_que.condition->position,
                                    " (condition du tant que)", &continuer)) {
                    valeur_liberer(&condition);
                    return false;
                }
                valeur_liberer(&condition);
                if (!continuer) {
                    return true;
                }
            }

            portee = environnement_creer(e);
            if (portee == NULL) {
                return false;
            }
            if (!executer_bloc(i->comme.tant_que.corps,
                               i->comme.tant_que.nombre_corps, portee)) {
                environnement_liberer(portee);
                return false;
            }
            environnement_liberer(portee);
        }
    }

    case I_POUR_CHAQUE: {
        Valeur iterable = valeur_rien();
        Environnement *portee_boucle;

        if (!evaluer(i->comme.pour_chaque.iterable, e, &iterable)) {
            return false;
        }

        portee_boucle = environnement_creer(e);
        if (portee_boucle == NULL) {
            valeur_liberer(&iterable);
            return false;
        }
        environnement_definir(portee_boucle, i->comme.pour_chaque.nom,
                              valeur_rien(), true, i->position);

        if (iterable.type == V_LISTE) {
            size_t n = liste_taille(iterable.comme.objet);
            for (size_t k = 0; k < n; k++) {
                Valeur element = liste_obtenir(iterable.comme.objet, k);
                Environnement *portee_iteration = environnement_creer(portee_boucle);
                Emplacement *emp;

                if (portee_iteration == NULL) {
                    valeur_liberer(&element);
                    valeur_liberer(&iterable);
                    environnement_liberer(portee_boucle);
                    return false;
                }
                emp = environnement_localiser(portee_boucle, i->comme.pour_chaque.nom);
                if (emp != NULL) {
                    valeur_liberer(&emp->valeur);
                    emp->valeur = element;
                }
                if (!executer_bloc(i->comme.pour_chaque.corps,
                                   i->comme.pour_chaque.nombre_corps,
                                   portee_iteration)) {
                    environnement_liberer(portee_iteration);
                    valeur_liberer(&iterable);
                    environnement_liberer(portee_boucle);
                    return false;
                }
                environnement_liberer(portee_iteration);
            }
        } else if (iterable.type == V_TEXTE) {
            const char *texte = iterable.comme.texte.donnees;
            size_t longueur = utf8_longueur(texte);
            for (size_t k = 0; k < longueur; k++) {
                size_t debut = utf8_octets(texte, k);
                size_t fin = utf8_octets(texte, k + 1);
                Environnement *portee_iteration = environnement_creer(portee_boucle);
                Emplacement *emp;

                if (portee_iteration == NULL) {
                    valeur_liberer(&iterable);
                    environnement_liberer(portee_boucle);
                    return false;
                }
                emp = environnement_localiser(portee_boucle, i->comme.pour_chaque.nom);
                if (emp != NULL) {
                    valeur_liberer(&emp->valeur);
                    emp->valeur = valeur_texte(texte + debut, fin - debut);
                }
                if (!executer_bloc(i->comme.pour_chaque.corps,
                                   i->comme.pour_chaque.nombre_corps,
                                   portee_iteration)) {
                    environnement_liberer(portee_iteration);
                    valeur_liberer(&iterable);
                    environnement_liberer(portee_boucle);
                    return false;
                }
                environnement_liberer(portee_iteration);
            }
        } else {
            erreur_signaler(ERREUR_TYPE, i->comme.pour_chaque.iterable->position,
                            "« pour chaque » ne peut parcourir qu’une liste ou une "
                            "chaîne, mais l’expression vaut %s.",
                            nom_type_valeur(&iterable));
            valeur_liberer(&iterable);
            environnement_liberer(portee_boucle);
            return false;
        }

        valeur_liberer(&iterable);
        environnement_liberer(portee_boucle);
        return true;
    }

    case I_FONCTION: {
        Fonction *f = calloc(1, sizeof *f);
        Valeur v;

        if (f == NULL) {
            erreur_signaler(ERREUR_MEMOIRE, i->position, "Mémoire insuffisante.");
            return false;
        }
        f->nombre_parametres = i->comme.fonction.nombre_parametres;
        f->parametres = calloc(f->nombre_parametres ? f->nombre_parametres : 1, sizeof(char *));
        for (size_t k = 0; k < f->nombre_parametres; k++) {
            f->parametres[k] = strdup(i->comme.fonction.parametres[k]);
        }
        f->corps = instructions_copier(i->comme.fonction.corps,
                                       i->comme.fonction.nombre_corps);
        f->nombre_corps = i->comme.fonction.nombre_corps;
        f->refs = 1;
        f->portee = e;
        environnement_retenir(e);
        f->nom = strdup(i->comme.fonction.nom);

        memset(&v, 0, sizeof v);
        v.type = V_FONCTION;
        v.comme.fonction = (Fonction *)f;
        return environnement_definir(e, i->comme.fonction.nom, v, false, i->position);
    }

    case I_RETOURNER: {
        Valeur v = valeur_rien();

        if (g_profondeur == 0) {
            erreur_signaler(ERREUR_EXECUTION, i->position,
                            "« retourner » ne peut être utilisé que dans le corps "
                            "d’une fonction.");
            return false;
        }
        if (i->comme.retourner.expression != NULL) {
            if (!evaluer(i->comme.retourner.expression, e, &v)) {
                return false;
            }
        }
        g_valeur_retour = v;
        g_retour_actif = true;
        g_position_retour = i->position;
        /* 用错误通道传递「返回」信号：调用方识别 g_retour_actif。 */
        return true;
    }
    }

    return true;
}

static bool executer_bloc(Instruction **instructions, size_t nombre, Environnement *e)
{
    for (size_t i = 0; i < nombre; i++) {
        if (!executer_instruction(instructions[i], e)) {
            return false;
        }
        if (g_retour_actif) {
            return true; /* propagation du retour */
        }
    }
    return true;
}

/* ------------------------------------------------------------------
 * 入口
 * ------------------------------------------------------------------ */
void interpreter_session_ouvrir(void)
{
    if (g_global != NULL) {
        return;
    }
    g_global = environnement_creer(NULL);
    g_profondeur = 0;
    g_retour_actif = false;
    g_valeur_retour = valeur_rien();
    primitives_installer();
}

void interpreter_session_fermer(void)
{
    Environnement *g = g_global;
    Emplacement *courant;

    if (g == NULL) {
        return;
    }
    g_global = NULL;

    /* Le cadre global peut être capturé par des fonctions qu’il contient :
     * un simple décompte laisserait un cycle. On le démonte donc de force,
     * en marquant « detruit » pour que les libérations déclenchées par les
     * valeurs ne le libèrent pas une seconde fois. */
    g->detruit = true;
    courant = g->emplacements;
    g->emplacements = NULL;
    while (courant != NULL) {
        Emplacement *suivant = courant->suivant;
        free(courant->nom);
        valeur_liberer(&courant->valeur);
        free(courant);
        courant = suivant;
    }
    free(g);
}

int interpreter_session_executer(Programme *programme)
{
    int resultat = 0;

    if (g_global == NULL) {
        interpreter_session_ouvrir();
        if (g_global == NULL) {
            return 1;
        }
    }
    g_profondeur = 0;
    g_retour_actif = false;

    if (!executer_bloc(programme->instructions, programme->nombre, g_global)) {
        resultat = 1;
    }
    return resultat;
}

/* ------------------------------------------------------------------
 * Portées publiques (langage d’interface)
 * ------------------------------------------------------------------ */
Environnement *interpreter_portee_creer(Environnement *parent)
{
    return environnement_creer(parent);
}

void interpreter_portee_liberer(Environnement *e)
{
    environnement_liberer(e);
}

bool interpreter_portee_definir(Environnement *e, const char *nom, Valeur v,
                               bool mutable_)
{
    Position pos = {NULL, 1, 1};

    return environnement_definir(e, nom, v, mutable_, pos);
}

bool interpreter_portee_lire(Environnement *e, const char *nom, Valeur *sortie)
{
    Emplacement *emp = environnement_localiser(e, nom);

    if (emp == NULL) {
        return false;
    }
    *sortie = valeur_copier(emp->valeur);
    return true;
}

bool interpreter_portee_affecter(Environnement *e, const char *nom, Valeur v)
{
    Position pos = {NULL, 1, 1};

    return environnement_lier(e, nom, v, pos);
}

bool interpreter_evaluer(Noeud *n, Environnement *e, Valeur *sortie)
{
    return evaluer(n, e, sortie);
}

bool interpreter_executer_bloc(Instruction **instructions, size_t nombre,
                               Environnement *e)
{
    g_retour_actif = false;
    return executer_bloc(instructions, nombre, e);
}

void interpreter_reinitialiser_erreur(void)
{
    erreur_reinitialiser();
}

/* Inclusion de module : analyse puis exécute un source dans la portée
 * globale courante, sans passer par « interpreter_programme » qui
 * ouvrirait et refermerait la session. */
int interpreter_executer_inclusion(const char *source, const char *fichier)
{
    ListeJetons jetons;
    Programme programme;

    if (g_global == NULL) {
        erreur_signaler(ERREUR_EXECUTION, (Position){fichier, 1, 1},
                        "Aucune session d’exécution n’est ouverte.");
        return 1;
    }
    if (!lexer_analyser(source, fichier, &jetons)) {
        lexer_liberer(&jetons);
        return 1;
    }
    if (!analyser_programme(&jetons, &programme)) {
        lexer_liberer(&jetons);
        return 1;
    }
    {
        bool ok = executer_bloc(programme.instructions, programme.nombre,
                                g_global);

        programme_liberer(&programme);
        lexer_liberer(&jetons);
        return ok ? 0 : 1;
    }
}

int interpreter_programme(Programme *programme, const char *source,
                          const char *fichier)
{
    int resultat;

    (void)source;
    (void)fichier;

    interpreter_session_ouvrir();
    if (g_global == NULL) {
        return 1;
    }
    resultat = interpreter_session_executer(programme);
    interpreter_session_fermer();
    return resultat;
}
