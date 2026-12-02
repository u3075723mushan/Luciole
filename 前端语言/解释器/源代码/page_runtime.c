#include "page_runtime.h"

#include "analyseur.h"
#include "interpreteur.h"
#include "page_analyseur.h"
#include "page_grammaire.h"
#include "page_json.h"
#include "page_formats.h"
#include "page_runtime_interne.h"
#include "page_util.h"

#include <math.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static PageRuntime *g_runtime = NULL;

/* ------------------------------------------------------------------
 * Erreurs
 * ------------------------------------------------------------------ */
void page_runtime_signaler(PageRuntime *rt, Position pos, const char *format, ...)
{
    char tampon[2048];
    va_list ap;
    PageTampon texte;

    va_start(ap, format);
    vsnprintf(tampon, sizeof tampon, format, ap);
    va_end(ap);

    page_tampon_init(&texte);
    if (pos.fichier != NULL && pos.ligne > 0) {
        page_tampon_ajouter_f(&texte, "%s:%d:%d : ", pos.fichier, pos.ligne,
                              pos.colonne);
    }
    page_tampon_ajouter_texte(&texte, tampon);
    free(rt->erreur);
    rt->erreur = page_dupliquer(texte.donnees != NULL ? texte.donnees : tampon);
    page_tampon_liberer(&texte);
    if (rt->erreur == NULL) {
        rt->erreur = page_dupliquer("Erreur du moteur d’interface.");
    }
}

void page_runtime_signaler_courante(PageRuntime *rt, const char *contexte)
{
    Position pos = erreur_position_courante();
    const char *message = erreur_message_courant();

    page_runtime_signaler(rt, pos, "%s : %s", contexte,
                        message != NULL && message[0] != '\0' ? message
                                                              : "erreur inconnue");
}

static void vider_erreur(PageRuntime *rt)
{
    free(rt->erreur);
    rt->erreur = NULL;
}

/* ------------------------------------------------------------------
 * Valeurs
 * ------------------------------------------------------------------ */
char *page_valeur_vers_affichage(const Valeur *v)
{
    char tampon[128];

    if (v == NULL) {
        return page_dupliquer("");
    }
    switch (v->type) {
    case V_RIEN:
        return page_dupliquer("");
    case V_TEXTE:
        return page_dupliquer_n(v->comme.texte.donnees != NULL
                                     ? v->comme.texte.donnees : "",
                                 v->comme.texte.longueur);
    case V_BOOLEEN:
        return page_dupliquer(v->comme.booleen ? "vrai" : "faux");
    case V_NOMBRE:
        if (v->grand != NULL) {
            return page_dupliquer(v->grand);
        }
        if (v->comme.texte.entier) {
            snprintf(tampon, sizeof tampon, "%.0f", v->comme.nombre);
        } else {
            snprintf(tampon, sizeof tampon, "%.10g", v->comme.nombre);
        }
        return page_dupliquer(tampon);
    default:
        return valeur_vers_texte(v);
    }
}

bool page_valeur_est_vraie(const Valeur *v)
{
    if (v == NULL) {
        return false;
    }
    switch (v->type) {
    case V_BOOLEEN: return v->comme.booleen;
    case V_RIEN: return false;
    case V_NOMBRE: return v->comme.nombre != 0;
    case V_TEXTE: return v->comme.texte.longueur > 0;
    case V_LISTE: return liste_taille(v->comme.objet) > 0;
    case V_DICTIONNAIRE: return dictionnaire_taille(v->comme.objet) > 0;
    default: return true;
    }
}

static bool valeurs_egales(const Valeur *a, const Valeur *b)
{
    return valeur_egale(a, b);
}

/* ------------------------------------------------------------------
 * Locaux de boucle / composant
 * ------------------------------------------------------------------ */
PageLocaux *page_locaux_ajouter(PageLocaux *parent, const char *nom,
                                const Valeur *valeur)
{
    PageLocaux *l = calloc(1, sizeof *l);

    if (l == NULL) {
        return NULL;
    }
    l->parent = parent;
    l->nom = page_dupliquer(nom);
    l->valeur = valeur != NULL ? valeur_copier(*valeur) : valeur_rien();
    return l;
}

PageLocaux *page_locaux_copier(PageLocaux *source)
{
    PageLocaux *copie;

    if (source == NULL) {
        return NULL;
    }
    copie = calloc(1, sizeof *copie);
    if (copie == NULL) {
        return NULL;
    }
    copie->nom = page_dupliquer(source->nom);
    copie->valeur = valeur_copier(source->valeur);
    copie->parent = page_locaux_copier(source->parent);
    return copie;
}

void page_locaux_liberer(PageLocaux *locaux)
{
    while (locaux != NULL) {
        PageLocaux *parent = locaux->parent;

        free(locaux->nom);
        valeur_liberer(&locaux->valeur);
        free(locaux);
        locaux = parent;
    }
}

Environnement *page_locaux_ouvrir(PageRuntime *rt, PageLocaux *locaux)
{
    Environnement *env = interpreter_portee_creer(rt->env);
    PageLocaux *l;

    if (env == NULL) {
        return NULL;
    }
    for (l = locaux; l != NULL; l = l->parent) {
        if (!interpreter_portee_definir(env, l->nom, valeur_copier(l->valeur),
                                        true)) {
            interpreter_portee_liberer(env);
            return NULL;
        }
    }
    return env;
}

void page_locaux_fermer(Environnement *env)
{
    interpreter_portee_liberer(env);
}

/* ------------------------------------------------------------------
 * États
 * ------------------------------------------------------------------ */
long page_etat_index(PageRuntime *rt, const char *nom)
{
    if (rt == NULL || nom == NULL) {
        return -1;
    }
    for (size_t i = 0; i < rt->nombre_etats; i++) {
        if (page_texte_egal(rt->etats[i].nom, nom)) {
            return (long)i;
        }
    }
    return -1;
}

void page_etats_instantane(PageRuntime *rt)
{
    for (size_t i = 0; i < rt->nombre_etats; i++) {
        Valeur v = valeur_rien();

        if (!interpreter_portee_lire(rt->env, rt->etats[i].nom, &v)) {
            v = valeur_rien();
        }
        if (rt->instantane != NULL) {
            valeur_liberer(&rt->instantane[i]);
            rt->instantane[i] = v;
        }
    }
}

static void collecter_noms_noeud(Noeud *n, char ***liste, size_t *nombre,
                                 size_t *capacite)
{
    if (n == NULL) {
        return;
    }
    switch (n->type) {
    case N_NOM: {
        for (size_t i = 0; i < *nombre; i++) {
            if (page_texte_egal((*liste)[i], n->comme.nom.nom)) {
                return;
            }
        }
        if (*nombre == *capacite) {
            size_t c = *capacite == 0 ? 8 : *capacite * 2;
            char **nouveaux = realloc(*liste, c * sizeof *nouveaux);

            if (nouveaux == NULL) {
                return;
            }
            *liste = nouveaux;
            *capacite = c;
        }
        (*liste)[(*nombre)++] = page_dupliquer(n->comme.nom.nom);
        return;
    }
    case N_LISTE:
        for (size_t i = 0; i < n->comme.liste.nombre; i++) {
            collecter_noms_noeud(n->comme.liste.elements[i], liste, nombre, capacite);
        }
        return;
    case N_DICTIONNAIRE:
        for (size_t i = 0; i < n->comme.dictionnaire.nombre; i++) {
            collecter_noms_noeud(n->comme.dictionnaire.cles[i], liste, nombre, capacite);
            collecter_noms_noeud(n->comme.dictionnaire.valeurs[i], liste, nombre, capacite);
        }
        return;
    case N_UNAIRE:
        collecter_noms_noeud(n->comme.unaire.operande, liste, nombre, capacite);
        return;
    case N_BINAIRE:
        collecter_noms_noeud(n->comme.binaire.gauche, liste, nombre, capacite);
        collecter_noms_noeud(n->comme.binaire.droite, liste, nombre, capacite);
        return;
    case N_APPEL:
        collecter_noms_noeud(n->comme.appel.fonction, liste, nombre, capacite);
        for (size_t i = 0; i < n->comme.appel.nombre; i++) {
            collecter_noms_noeud(n->comme.appel.arguments[i], liste, nombre, capacite);
        }
        return;
    case N_INDEX:
        collecter_noms_noeud(n->comme.index.objet, liste, nombre, capacite);
        collecter_noms_noeud(n->comme.index.indice, liste, nombre, capacite);
        return;
    case N_FONCTION_ANONYME:
        return;
    default:
        return;
    }
}


static void liberer_etats(PageRuntime *rt);

bool page_etats_charger(PageRuntime *rt)
{
    PageDocument *doc = rt->document;
    size_t derives = 0;

    rt->nombre_etats = doc->nombre_etats;
    rt->etats = calloc(rt->nombre_etats ? rt->nombre_etats : 1,
                       sizeof *rt->etats);
    rt->instantane = calloc(rt->nombre_etats ? rt->nombre_etats : 1,
                            sizeof *rt->instantane);
    if (rt->etats == NULL || rt->instantane == NULL) {
        page_runtime_signaler(rt, doc->position, "Mémoire insuffisante pour les états.");
        /* Un tableau partiellement alloué ne doit pas survivre : les boucles
         * qui parcourent `nombre_etats` liraient des entrées sans nom. */
        liberer_etats(rt);
        return false;
    }

    for (size_t i = 0; i < doc->nombre_etats; i++) {
        PageEtatRuntime *etat = &rt->etats[i];
        char **deps = NULL;
        size_t nombre_deps = 0;
        size_t capacite = 0;

        etat->nom = page_dupliquer(doc->etats[i].nom);
        etat->expression = doc->etats[i].expression;
        etat->derive = doc->etats[i].derive;
        collecter_noms_noeud(etat->expression, &deps, &nombre_deps, &capacite);
        /* ne conserver que les noms qui sont réellement des états */
        for (size_t k = 0; k < nombre_deps; k++) {
            bool trouve = false;

            for (size_t j = 0; j < doc->nombre_etats; j++) {
                if (page_texte_egal(doc->etats[j].nom, deps[k])) {
                    trouve = true;
                    break;
                }
            }
            if (trouve) {
                etat->dependances = realloc(etat->dependances,
                                            (etat->nombre_dependances + 1) *
                                            sizeof *etat->dependances);
                etat->dependances[etat->nombre_dependances++] =
                    page_dupliquer(deps[k]);
            }
            free(deps[k]);
        }
        free(deps);
        if (etat->derive) {
            derives++;
        } else {
            Valeur valeur = valeur_rien();

            erreur_reinitialiser();
            if (!interpreter_evaluer(etat->expression, rt->env, &valeur)) {
                page_runtime_signaler_courante(rt, "État initial");
                valeur_liberer(&valeur);
                return false;
            }
            if (!interpreter_portee_definir(rt->env, etat->nom, valeur, true)) {
                page_runtime_signaler_courante(rt, "État initial");
                return false;
            }
        }
    }

    /* Valeurs dérivées : plusieurs passes pour les dépendances en avant. */
    for (size_t passe = 0; passe <= derives; passe++) {
        bool change = false;

        for (size_t i = 0; i < doc->nombre_etats; i++) {
            PageEtatRuntime *etat = &rt->etats[i];
            Valeur ancienne = valeur_rien();
            Valeur nouvelle = valeur_rien();
            bool existe;

            if (!etat->derive) {
                continue;
            }
            existe = interpreter_portee_lire(rt->env, etat->nom, &ancienne);
            erreur_reinitialiser();
            if (!interpreter_evaluer(etat->expression, rt->env, &nouvelle)) {
                page_runtime_signaler_courante(rt, "Valeur dérivée");
                valeur_liberer(&ancienne);
                valeur_liberer(&nouvelle);
                return false;
            }
            if (!existe) {
                if (!interpreter_portee_definir(rt->env, etat->nom,
                                                valeur_copier(nouvelle), true)) {
                    page_runtime_signaler_courante(rt, "Valeur dérivée");
                    valeur_liberer(&ancienne);
                    valeur_liberer(&nouvelle);
                    return false;
                }
                change = true;
            } else if (!valeurs_egales(&ancienne, &nouvelle)) {
                interpreter_portee_affecter(rt->env, etat->nom,
                                            valeur_copier(nouvelle));
                change = true;
            }
            valeur_liberer(&ancienne);
            valeur_liberer(&nouvelle);
        }
        if (!change) {
            break;
        }
        if (passe == derives) {
            page_runtime_signaler(rt, doc->position,
                                "Les valeurs dérivées forment un cycle : "
                                "aucune valeur stable n’a été trouvée.");
            return false;
        }
    }
    page_etats_instantane(rt);
    return true;
}

bool page_etats_recalculer_derives(PageRuntime *rt)
{
    bool change = false;

    for (int passe = 0; passe <= (int)rt->nombre_etats; passe++) {
        bool passe_change = false;

        for (size_t i = 0; i < rt->nombre_etats; i++) {
            PageEtatRuntime *etat = &rt->etats[i];
            Valeur ancienne = valeur_rien();
            Valeur nouvelle = valeur_rien();
            bool existe;

            if (!etat->derive) {
                continue;
            }
            existe = interpreter_portee_lire(rt->env, etat->nom, &ancienne);
            erreur_reinitialiser();
            if (!interpreter_evaluer(etat->expression, rt->env, &nouvelle)) {
                page_runtime_signaler_courante(rt, "Valeur dérivée");
                valeur_liberer(&ancienne);
                valeur_liberer(&nouvelle);
                return false;
            }
            if (!existe) {
                interpreter_portee_definir(rt->env, etat->nom,
                                           valeur_copier(nouvelle), true);
                passe_change = true;
            } else if (!valeurs_egales(&ancienne, &nouvelle)) {
                interpreter_portee_affecter(rt->env, etat->nom,
                                            valeur_copier(nouvelle));
                passe_change = true;
            }
            valeur_liberer(&ancienne);
            valeur_liberer(&nouvelle);
        }
        if (!passe_change) {
            break;
        }
        change = true;
        if (passe == (int)rt->nombre_etats) {
            page_runtime_signaler(rt, rt->document->position,
                                "Cycle détecté dans les valeurs dérivées.");
            return false;
        }
    }
    return change;
}

bool page_etats_appliquer(PageRuntime *rt, const char *nom, Valeur valeur)
{
    long index = page_etat_index(rt, nom);

    if (index < 0) {
        page_runtime_signaler(rt, rt->document->position,
                            "L’état « %s » n’existe pas.", nom);
        valeur_liberer(&valeur);
        return false;
    }
    if (rt->etats[index].derive) {
        valeur_liberer(&valeur);
        return false;
    }
    if (!interpreter_portee_affecter(rt->env, nom, valeur)) {
        page_runtime_signaler_courante(rt, "Mise à jour d’état");
        return false;
    }
    page_etats_recalculer_derives(rt);
    return true;
}

/* ------------------------------------------------------------------
 * Attributs de nœud
 * ------------------------------------------------------------------ */
const Valeur *page_noeud_attribut(const PageNoeud *noeud, const char *nom)
{
    if (noeud == NULL || nom == NULL) {
        return NULL;
    }
    for (size_t i = 0; i < noeud->nombre_attributs; i++) {
        if (page_texte_egal(noeud->attributs[i].nom, nom) &&
            noeud->attributs[i].nombre_valeurs > 0) {
            return &noeud->attributs[i].valeurs[0];
        }
    }
    return NULL;
}

const char *page_noeud_texte_attribut(const PageNoeud *noeud, const char *nom)
{
    const Valeur *v = page_noeud_attribut(noeud, nom);

    if (v == NULL || v->type != V_TEXTE) {
        return NULL;
    }
    return v->comme.texte.donnees;
}

double page_noeud_nombre_attribut(const PageNoeud *noeud, const char *nom,
                                  double defaut)
{
    const Valeur *v = page_noeud_attribut(noeud, nom);

    if (v == NULL) {
        return defaut;
    }
    if (v->type == V_NOMBRE) {
        return v->comme.nombre;
    }
    if (v->type == V_TEXTE) {
        return strtod(v->comme.texte.donnees, NULL);
    }
    return defaut;
}

bool page_noeud_bool_attribut(const PageNoeud *noeud, const char *nom)
{
    const Valeur *v = page_noeud_attribut(noeud, nom);

    return v != NULL && page_valeur_est_vraie(v);
}

Noeud *page_noeud_expression_attribut(const PageNoeud *noeud, const char *nom)
{
    if (noeud == NULL || nom == NULL) {
        return NULL;
    }
    for (size_t i = 0; i < noeud->nombre_attributs; i++) {
        if (page_texte_egal(noeud->attributs[i].nom, nom)) {
            return noeud->attributs[i].expression;
        }
    }
    return NULL;
}

/* ------------------------------------------------------------------
 * Hôte : fonctions exposées à Luciole
 * ------------------------------------------------------------------ */
static Valeur nat_naviguer(Valeur *arguments, int nombre, Position pos)
{
    const char *chemin;

    if (g_runtime == NULL || nombre < 1 || arguments[0].type != V_TEXTE) {
        erreur_signaler(ERREUR_TYPE, pos,
                        "« naviguer » attend le chemin d’une route.");
        return valeur_rien();
    }
    chemin = arguments[0].comme.texte.donnees;
    if (!page_runtime_naviguer(g_runtime, chemin)) {
        if (g_runtime->hote.naviguer != NULL) {
            g_runtime->hote.naviguer(g_runtime->hote.contexte, chemin);
        } else {
            erreur_signaler(ERREUR_VALEUR, pos,
                            "La route « %s » n’existe pas.", chemin);
        }
    }
    return valeur_rien();
}

static Valeur nat_journal(Valeur *arguments, int nombre, Position pos)
{
    char *texte;

    (void)pos;
    if (nombre < 1) {
        return valeur_rien();
    }
    texte = page_valeur_vers_affichage(&arguments[0]);
    if (g_runtime != NULL && g_runtime->hote.journal != NULL) {
        g_runtime->hote.journal(g_runtime->hote.contexte,
                                texte != NULL ? texte : "");
    } else {
        fprintf(stderr, "[luciole] %s\n", texte != NULL ? texte : "");
    }
    free(texte);
    return valeur_rien();
}

static bool requete_autorisee(PageRuntime *rt, const char *url)
{
    if (rt->hote.origine == NULL || rt->hote.origine[0] == '\0') {
        return true;
    }
    if (url == NULL) {
        return false;
    }
    if (url[0] == '/') {
        return true;
    }
    return strncmp(url, rt->hote.origine, strlen(rt->hote.origine)) == 0;
}

static Valeur nat_requete(Valeur *arguments, int nombre, Position pos)
{
    Valeur resultat = valeur_dictionnaire();
    const char *url;
    const char *methode = "get";
    const char *corps = NULL;
    const char *entetes = NULL;
    char *brut = NULL;

    if (g_runtime == NULL || g_runtime->hote.requete == NULL ||
        !g_runtime->hote.autoriser_reseau) {
        erreur_signaler(ERREUR_EXECUTION, pos,
                        "L’accès réseau n’est pas autorisé pour cette page.");
        dictionnaire_definir(resultat.comme.objet, "ok", valeur_booleen(false));
        dictionnaire_definir(resultat.comme.objet, "erreur",
                             valeur_texte_copie("réseau non autorisé"));
        return resultat;
    }
    if (nombre < 1 || arguments[0].type != V_TEXTE) {
        erreur_signaler(ERREUR_TYPE, pos, "« requête » attend une URL.");
        dictionnaire_definir(resultat.comme.objet, "ok", valeur_booleen(false));
        return resultat;
    }
    url = arguments[0].comme.texte.donnees;
    if (!requete_autorisee(g_runtime, url)) {
        erreur_signaler(ERREUR_EXECUTION, pos,
                        "Requête refusée : origine différente de « %s ».",
                        g_runtime->hote.origine);
        dictionnaire_definir(resultat.comme.objet, "ok", valeur_booleen(false));
        dictionnaire_definir(resultat.comme.objet, "erreur",
                             valeur_texte_copie("origine refusée"));
        return resultat;
    }
    if (nombre >= 2 && arguments[1].type == V_TEXTE) {
        methode = arguments[1].comme.texte.donnees;
    }
    if (nombre >= 3) {
        if (arguments[2].type == V_TEXTE) {
            corps = arguments[2].comme.texte.donnees;
        } else {
            corps = NULL;
        }
    }
    if (nombre >= 4 && arguments[3].type == V_TEXTE) {
        entetes = arguments[3].comme.texte.donnees;
    }
    brut = g_runtime->hote.requete(g_runtime->hote.contexte, methode, url,
                                   corps, entetes);
    if (brut == NULL) {
        dictionnaire_definir(resultat.comme.objet, "ok", valeur_booleen(false));
        dictionnaire_definir(resultat.comme.objet, "erreur",
                             valeur_texte_copie("requête échouée"));
        return resultat;
    }
    {
        char *erreur = NULL;
        Valeur analyse = page_json_analyser(brut, strlen(brut), &erreur);

        if (analyse.type == V_DICTIONNAIRE) {
            const Valeur *statut = dictionnaire_chercher(analyse.comme.objet,
                                                         "statut");
            bool ok = statut != NULL && statut->type == V_NOMBRE &&
                      statut->comme.nombre >= 200 && statut->comme.nombre < 400;

            dictionnaire_definir(analyse.comme.objet, "ok", valeur_booleen(ok));
            valeur_liberer(&resultat);
            resultat = analyse;
        } else {
            valeur_liberer(&analyse);
            dictionnaire_definir(resultat.comme.objet, "ok", valeur_booleen(true));
            dictionnaire_definir(resultat.comme.objet, "corps",
                                 valeur_texte_copie(brut));
        }
        free(erreur);
    }
    free(brut);
    return resultat;
}

static Valeur nat_depuis_json(Valeur *arguments, int nombre, Position pos)
{
    char *erreur = NULL;
    Valeur v;

    if (nombre < 1 || arguments[0].type != V_TEXTE) {
        erreur_signaler(ERREUR_TYPE, pos, "« depuis_json » attend une chaîne.");
        return valeur_rien();
    }
    v = page_json_analyser(arguments[0].comme.texte.donnees,
                           arguments[0].comme.texte.longueur, &erreur);
    if (erreur != NULL) {
        erreur_signaler(ERREUR_VALEUR, pos, "JSON invalide : %s", erreur);
        free(erreur);
    }
    return v;
}

static Valeur nat_vers_json(Valeur *arguments, int nombre, Position pos)
{
    char *json;

    (void)pos;
    if (nombre < 1) {
        return valeur_texte_copie("null");
    }
    json = page_json_serialiser(&arguments[0]);
    if (json == NULL) {
        return valeur_texte_copie("null");
    }
    {
        Valeur v = valeur_texte_copie(json);
        free(json);
        return v;
    }
}

static Valeur nat_lire_stockage(Valeur *arguments, int nombre, Position pos)
{
    char *valeur = NULL;

    if (g_runtime == NULL || g_runtime->hote.lire_stockage == NULL ||
        !g_runtime->hote.autoriser_fichiers || nombre < 1 ||
        arguments[0].type != V_TEXTE) {
        (void)pos;
        return valeur_rien();
    }
    valeur = g_runtime->hote.lire_stockage(g_runtime->hote.contexte,
                                           arguments[0].comme.texte.donnees);
    if (valeur == NULL) {
        return valeur_rien();
    }
    {
        Valeur v = valeur_texte_copie(valeur);
        free(valeur);
        return v;
    }
}

static Valeur nat_ecrire_stockage(Valeur *arguments, int nombre, Position pos)
{
    char *texte;
    bool ok = false;

    if (g_runtime != NULL && g_runtime->hote.ecrire_stockage != NULL &&
        g_runtime->hote.autoriser_fichiers && nombre >= 2 &&
        arguments[0].type == V_TEXTE) {
        texte = page_valeur_vers_affichage(&arguments[1]);
        ok = g_runtime->hote.ecrire_stockage(g_runtime->hote.contexte,
                                             arguments[0].comme.texte.donnees,
                                             texte != NULL ? texte : "");
        free(texte);
    } else {
        (void)pos;
    }
    return valeur_booleen(ok);
}

static Valeur nat_lire_fichier_page(Valeur *arguments, int nombre, Position pos)
{
    size_t taille = 0;
    char *contenu;

    if (g_runtime == NULL || !g_runtime->hote.autoriser_fichiers) {
        erreur_signaler(ERREUR_EXECUTION, pos,
                        "La lecture de fichiers locaux est refusée à cette page.");
        return valeur_rien();
    }
    if (nombre < 1 || arguments[0].type != V_TEXTE) {
        erreur_signaler(ERREUR_TYPE, pos, "« lire_fichier » attend un chemin.");
        return valeur_rien();
    }
    contenu = page_lire_fichier(arguments[0].comme.texte.donnees, &taille);
    if (contenu == NULL) {
        erreur_signaler(ERREUR_VALEUR, pos, "Fichier introuvable.");
        return valeur_rien();
    }
    {
        Valeur v = valeur_texte_copie(contenu);
        free(contenu);
        return v;
    }
}

static Valeur nat_choisir_fichier(Valeur *arguments, int nombre, Position pos)
{
    char *chemin;
    const char *filtre = NULL;

    (void)pos;
    if (g_runtime == NULL || g_runtime->hote.choisir_fichier == NULL ||
        !g_runtime->hote.autoriser_fichiers) {
        erreur_signaler(ERREUR_EXECUTION, pos,
                        "L’accès aux fichiers locaux est refusé à cette page.");
        return valeur_rien();
    }
    if (nombre >= 1 && arguments[0].type == V_TEXTE) {
        filtre = arguments[0].comme.texte.donnees;
    }
    chemin = g_runtime->hote.choisir_fichier(g_runtime->hote.contexte, filtre);
    if (chemin == NULL) {
        return valeur_rien();
    }
    {
        Valeur v = valeur_texte_copie(chemin);
        free(chemin);
        return v;
    }
}

static PageWs *trouver_ws(PageRuntime *rt, int id)
{
    for (size_t i = 0; i < rt->nombre_ws; i++) {
        if (rt->ws[i].id == id) {
            return &rt->ws[i];
        }
    }
    return NULL;
}

static Valeur nat_ouvrir_websocket(Valeur *arguments, int nombre, Position pos)
{
    char *erreur = NULL;
    void *client;

    if (g_runtime == NULL || g_runtime->hote.ws_ouvrir == NULL) {
        erreur_signaler(ERREUR_EXECUTION, pos,
                        "Aucun client WebSocket n’est disponible.");
        return valeur_rien();
    }
    if (nombre < 1 || arguments[0].type != V_TEXTE) {
        erreur_signaler(ERREUR_TYPE, pos, "« ouvrir_websocket » attend une URL.");
        return valeur_rien();
    }
    if (g_runtime->hote.origine != NULL) {
        const char *url = arguments[0].comme.texte.donnees;
        const char *origine = g_runtime->hote.origine;
        const char *a = strstr(url, "://");
        const char *o = strstr(origine, "://");
        bool meme_hote = false;

        if (a != NULL && o != NULL) {
            const char *a_fin = strchr(a + 3, '/');
            const char *o_fin = strchr(o + 3, '/');
            size_t la = a_fin != NULL ? (size_t)(a_fin - (a + 3))
                                      : strlen(a + 3);
            size_t lo = o_fin != NULL ? (size_t)(o_fin - (o + 3))
                                      : strlen(o + 3);

            meme_hote = la == lo && strncmp(a + 3, o + 3, la) == 0;
        }
        if (!meme_hote) {
            erreur_signaler(ERREUR_EXECUTION, pos,
                            "WebSocket refusé : origine différente de « %s ».",
                            origine);
            return valeur_rien();
        }
    }
    client = g_runtime->hote.ws_ouvrir(g_runtime->hote.contexte,
                                       arguments[0].comme.texte.donnees, &erreur);
    if (client == NULL) {
        erreur_signaler(ERREUR_EXECUTION, pos, "WebSocket : %s",
                        erreur != NULL ? erreur : "connexion impossible");
        free(erreur);
        return valeur_rien();
    }
    free(erreur);
    g_runtime->ws = realloc(g_runtime->ws,
                            (g_runtime->nombre_ws + 1) * sizeof *g_runtime->ws);
    if (g_runtime->ws == NULL) {
        g_runtime->hote.ws_fermer(g_runtime->hote.contexte, client);
        return valeur_rien();
    }
    g_runtime->ws[g_runtime->nombre_ws].id = ++g_runtime->prochain_id_ws;
    g_runtime->ws[g_runtime->nombre_ws].client = client;
    return valeur_nombre((double)g_runtime->ws[g_runtime->nombre_ws++].id, true);
}

static Valeur nat_envoyer_websocket(Valeur *arguments, int nombre, Position pos)
{
    PageWs *ws;

    if (g_runtime == NULL || nombre < 2 || arguments[0].type != V_NOMBRE ||
        arguments[1].type != V_TEXTE) {
        erreur_signaler(ERREUR_TYPE, pos,
                        "« envoyer_websocket » attend (identifiant, texte).");
        return valeur_booleen(false);
    }
    ws = trouver_ws(g_runtime, (int)arguments[0].comme.nombre);
    if (ws == NULL || g_runtime->hote.ws_envoyer == NULL) {
        return valeur_booleen(false);
    }
    return valeur_booleen(g_runtime->hote.ws_envoyer(g_runtime->hote.contexte,
                                                     ws->client,
                                                     arguments[1].comme.texte.donnees));
}

static Valeur nat_recevoir_websocket(Valeur *arguments, int nombre, Position pos)
{
    PageWs *ws;
    char *message;

    (void)pos;
    if (g_runtime == NULL || nombre < 1 || arguments[0].type != V_NOMBRE ||
        g_runtime->hote.ws_recevoir == NULL) {
        return valeur_rien();
    }
    ws = trouver_ws(g_runtime, (int)arguments[0].comme.nombre);
    if (ws == NULL) {
        return valeur_rien();
    }
    message = g_runtime->hote.ws_recevoir(g_runtime->hote.contexte, ws->client);
    if (message == NULL) {
        return valeur_rien();
    }
    {
        Valeur v = valeur_texte_copie(message);
        free(message);
        return v;
    }
}

static Valeur nat_fermer_websocket(Valeur *arguments, int nombre, Position pos)
{
    PageWs *ws;

    (void)pos;
    if (g_runtime == NULL || nombre < 1 || arguments[0].type != V_NOMBRE) {
        return valeur_rien();
    }
    ws = trouver_ws(g_runtime, (int)arguments[0].comme.nombre);
    if (ws != NULL) {
        if (g_runtime->hote.ws_fermer != NULL) {
            g_runtime->hote.ws_fermer(g_runtime->hote.contexte, ws->client);
        }
        ws->client = NULL;
    }
    return valeur_rien();
}

static Valeur nat_definir_intervalle(Valeur *arguments, int nombre, Position pos)
{
    PageMinuterie *nouveaux;

    if (g_runtime == NULL || nombre < 2 || arguments[0].type != V_NOMBRE ||
        arguments[1].type != V_FONCTION) {
        erreur_signaler(ERREUR_TYPE, pos,
                        "« définir_intervalle » attend (millisecondes, fonction).");
        return valeur_rien();
    }
    nouveaux = realloc(g_runtime->minuteries,
                       (g_runtime->nombre_minuteries + 1) * sizeof *nouveaux);
    if (nouveaux == NULL) {
        return valeur_rien();
    }
    g_runtime->minuteries = nouveaux;
    {
        PageMinuterie *m = &g_runtime->minuteries[g_runtime->nombre_minuteries];

        m->id = ++g_runtime->prochain_id_minuterie;
        m->intervalle = arguments[0].comme.nombre > 10 ? arguments[0].comme.nombre : 10;
        m->prochaine = g_runtime->temps + m->intervalle;
        m->fonction = valeur_copier(arguments[1]);
        g_runtime->nombre_minuteries++;
        return valeur_nombre((double)m->id, true);
    }
}

static Valeur nat_annuler_intervalle(Valeur *arguments, int nombre, Position pos)
{
    (void)pos;
    if (g_runtime == NULL || nombre < 1 || arguments[0].type != V_NOMBRE) {
        return valeur_booleen(false);
    }
    for (size_t i = 0; i < g_runtime->nombre_minuteries; i++) {
        if (g_runtime->minuteries[i].id == (int)arguments[0].comme.nombre) {
            valeur_liberer(&g_runtime->minuteries[i].fonction);
            memmove(g_runtime->minuteries + i, g_runtime->minuteries + i + 1,
                    (g_runtime->nombre_minuteries - i - 1) *
                        sizeof *g_runtime->minuteries);
            g_runtime->nombre_minuteries--;
            return valeur_booleen(true);
        }
    }
    return valeur_booleen(false);
}

static void installer_natif(PageRuntime *rt, const char *nom, NativeFn fn,
                            int arite_min, int arite_max)
{
    Native *native;

    if (rt->nombre_natifs >= sizeof rt->natifs / sizeof rt->natifs[0]) {
        return;
    }
    native = &rt->natifs[rt->nombre_natifs++];
    memset(native, 0, sizeof *native);
    native->nom = page_dupliquer(nom);
    native->appel = fn;
    native->arite = arite_min == arite_max ? arite_min : -1;
    native->arite_min = arite_min;
    native->arite_max = arite_max;
    {
        Valeur v;

        memset(&v, 0, sizeof v);
        v.type = V_NATIVE;
        v.comme.native = native;
        interpreter_portee_definir(rt->env, nom, v, false);
    }
}

static void installer_natifs(PageRuntime *rt)
{
    installer_natif(rt, "naviguer", nat_naviguer, 1, 1);
    installer_natif(rt, "journal", nat_journal, 1, 1);
    installer_natif(rt, "requête", nat_requete, 1, 4);
    installer_natif(rt, "depuis_json", nat_depuis_json, 1, 1);
    installer_natif(rt, "vers_json", nat_vers_json, 1, 1);
    installer_natif(rt, "lire_fichier", nat_lire_fichier_page, 1, 1);
    installer_natif(rt, "ouvrir_websocket", nat_ouvrir_websocket, 1, 1);
    installer_natif(rt, "envoyer_websocket", nat_envoyer_websocket, 2, 2);
    installer_natif(rt, "recevoir_websocket", nat_recevoir_websocket, 1, 1);
    installer_natif(rt, "fermer_websocket", nat_fermer_websocket, 1, 1);
    installer_natif(rt, "définir_intervalle", nat_definir_intervalle, 2, 2);
    installer_natif(rt, "annuler_intervalle", nat_annuler_intervalle, 1, 1);
    installer_natif(rt, "lire_stockage", nat_lire_stockage, 1, 1);
    installer_natif(rt, "écrire_stockage", nat_ecrire_stockage, 2, 2);
    installer_natif(rt, "choisir_fichier", nat_choisir_fichier, 0, 1);
}

/* ------------------------------------------------------------------
 * Runtime : cycle de vie
 * ------------------------------------------------------------------ */
PageRuntime *page_runtime_creer(const PageHote *hote)
{
    PageRuntime *rt = calloc(1, sizeof *rt);

    if (rt == NULL) {
        return NULL;
    }
    if (hote != NULL) {
        rt->hote = *hote;
    }
    rt->largeur = 1100;
    rt->hauteur = 720;
    rt->route = NULL;
    rt->temps = 0;
    return rt;
}

void page_runtime_activer(PageRuntime *rt)
{
    g_runtime = rt;
}

static void liberer_etats(PageRuntime *rt)
{
    for (size_t i = 0; i < rt->nombre_etats; i++) {
        free(rt->etats[i].nom);
        valeur_liberer(&rt->etats[i].valeur);
        for (size_t k = 0; k < rt->etats[i].nombre_dependances; k++) {
            free(rt->etats[i].dependances[k]);
        }
        free(rt->etats[i].dependances);
    }
    free(rt->etats);
    rt->etats = NULL;
    if (rt->instantane != NULL) {
        for (size_t i = 0; i < rt->nombre_etats; i++) {
            valeur_liberer(&rt->instantane[i]);
        }
        free(rt->instantane);
        rt->instantane = NULL;
    }
    rt->nombre_etats = 0;
}

static void reinitialiser(PageRuntime *rt)
{
    if (rt->racine != NULL) {
        page_arbre_liberer(rt->racine);
        rt->racine = NULL;
    }
    liberer_etats(rt);
    if (rt->env != NULL) {
        interpreter_portee_liberer(rt->env);
        rt->env = NULL;
    }
    for (size_t i = 0; i < rt->nombre_natifs; i++) {
        free((char *)rt->natifs[i].nom);
    }
    rt->nombre_natifs = 0;
    if (rt->hote.ws_fermer != NULL) {
        for (size_t i = 0; i < rt->nombre_ws; i++) {
            if (rt->ws[i].client != NULL) {
                rt->hote.ws_fermer(rt->hote.contexte, rt->ws[i].client);
            }
        }
    }
    free(rt->ws);
    rt->ws = NULL;
    rt->nombre_ws = 0;
    for (size_t i = 0; i < rt->nombre_minuteries; i++) {
        valeur_liberer(&rt->minuteries[i].fonction);
    }
    free(rt->minuteries);
    rt->minuteries = NULL;
    rt->nombre_minuteries = 0;
    if (rt->document != NULL) {
        page_document_liberer(rt->document);
        rt->document = NULL;
    }
    free(rt->titre);
    rt->titre = NULL;
    free(rt->route);
    rt->route = NULL;
    free(rt->source);
    rt->source = NULL;
    free(rt->fichier);
    rt->fichier = NULL;
    rt->soumission_en_cours = false;
    free(rt->source_differee);
    rt->source_differee = NULL;
    free(rt->fichier_differe);
    rt->fichier_differe = NULL;
    rt->focus = NULL;
    rt->survol = NULL;
    rt->presse = NULL;
    rt->cle_focus = 0;
    rt->theme = NULL;
    rt->en_cours = false;
    vider_erreur(rt);
}

void page_runtime_liberer(PageRuntime *rt)
{
    if (rt == NULL) {
        return;
    }
    page_runtime_arreter(rt);
    reinitialiser(rt);
    free(rt);
}

/* ------------------------------------------------------------------
 * Styles : conversion et cascade
 * ------------------------------------------------------------------ */
static bool appliquer_attribut_style(PageNoeud *noeud, PageAttributEvalue *a,
                                     PageResolveurTheme resolveur, void *contexte)
{
    PageValeur *valeurs;
    bool applique;

    if (a->nombre_valeurs == 0) {
        return false;
    }
    valeurs = calloc(a->nombre_valeurs, sizeof *valeurs);
    if (valeurs == NULL) {
        return false;
    }
    for (size_t i = 0; i < a->nombre_valeurs; i++) {
        Valeur *v = &a->valeurs[i];

        valeurs[i].position = noeud->modele != NULL ? noeud->modele->position
                                                    : (Position){NULL, 0, 0};
        switch (v->type) {
        case V_NOMBRE:
            valeurs[i].genre = PAGE_V_NOMBRE;
            valeurs[i].nombre = v->comme.nombre;
            break;
        case V_BOOLEEN:
            valeurs[i].genre = PAGE_V_BOOLEEN;
            valeurs[i].booleen = v->comme.booleen;
            break;
        case V_TEXTE:
            valeurs[i].genre = PAGE_V_TEXTE;
            valeurs[i].texte = page_dupliquer_n(v->comme.texte.donnees,
                                                v->comme.texte.longueur);
            break;
        case V_RIEN:
            valeurs[i].genre = PAGE_V_TEXTE;
            valeurs[i].texte = page_dupliquer("");
            break;
        default: {
            char *texte = page_valeur_vers_affichage(v);

            valeurs[i].genre = PAGE_V_TEXTE;
            valeurs[i].texte = texte;
            break;
        }
        }
    }
    applique = page_style_appliquer(&noeud->style, a->nom, valeurs,
                                    a->nombre_valeurs, resolveur, contexte);
    for (size_t i = 0; i < a->nombre_valeurs; i++) {
        free(valeurs[i].texte);
    }
    free(valeurs);
    return applique;
}

static const char *resoudre_theme_runtime(void *contexte, const char *cle)
{
    return page_runtime_theme_valeur((PageRuntime *)contexte, cle);
}

static void appliquer_ton(PageNoeud *noeud, const char *ton)
{
    PageCouleur accent = page_couleur_rgba(0.20, 0.51, 0.96, 1);

    if (ton == NULL) {
        return;
    }
    if (strcmp(ton, "erreur") == 0) {
        accent = page_couleur_rgba(0.90, 0.22, 0.27, 1);
    } else if (strcmp(ton, "succès") == 0 || strcmp(ton, "succes") == 0) {
        accent = page_couleur_rgba(0.18, 0.70, 0.44, 1);
    } else if (strcmp(ton, "alerte") == 0) {
        accent = page_couleur_rgba(0.98, 0.68, 0.20, 1);
    } else if (strcmp(ton, "info") == 0) {
        accent = page_couleur_rgba(0.20, 0.51, 0.96, 1);
    } else if (strcmp(ton, "primaire") == 0) {
        const char *v = page_runtime_theme_valeur(noeud->runtime, "accent");

        if (v != NULL) {
            page_couleur_analyser(v, &accent);
        }
    } else {
        return;
    }
    if (!noeud->style.a_fond) {
        noeud->style.fond = accent;
        noeud->style.a_fond = true;
    }
    if (!noeud->style.a_couleur) {
        noeud->style.couleur = page_couleur_rgba(1, 1, 1, 1);
        noeud->style.a_couleur = true;
    }
}

static void appliquer_style_feuille(PageNoeud *noeud, PageRuntime *rt,
                                    const PageCibleStyle *cible)
{
    PageDocument *doc = rt->document;
    double meilleure = -1;
    size_t ordre[64];
    int spec[64];
    size_t n = 0;
    PageCibleStyle c = *cible;
    PageSelecteur cache[64];
    bool cache_valide[64];

    (void)meilleure;
    for (size_t i = 0; i < doc->nombre_styles && n < 64; i++) {
        PageSelecteur s;
        PageCibleStyle cible_locale = c;

        if (!page_selecteur_analyser(doc->styles[i].selecteur, &s)) {
            continue;
        }
        cache[n] = s;
        cache_valide[n] = true;
        if (page_selecteur_correspond(&s, &cible_locale)) {
            ordre[n] = i;
            spec[n] = s.specificite;
            n++;
        } else {
            page_selecteur_liberer(&cache[n]);
            cache_valide[n] = false;
        }
    }

    /* tri stable par spécificité croissante, puis ordre du document */
    for (size_t i = 1; i < n; i++) {
        size_t k = i;

        while (k > 0 && spec[k - 1] > spec[k]) {
            size_t to = ordre[k];
            int ts = spec[k];
            PageSelecteur ts2 = cache[k];
            bool tv = cache_valide[k];

            ordre[k] = ordre[k - 1];
            spec[k] = spec[k - 1];
            cache[k] = cache[k - 1];
            cache_valide[k] = cache_valide[k - 1];
            ordre[k - 1] = to;
            spec[k - 1] = ts;
            cache[k - 1] = ts2;
            cache_valide[k - 1] = tv;
            k--;
        }
    }
    for (size_t i = 0; i < n; i++) {
        PageStyle *style = &doc->styles[ordre[i]];
        bool etat_ok = true;

        if (style->etat != NULL) {
            if (strcmp(style->etat, "survol") == 0) etat_ok = noeud->survol;
            else if (strcmp(style->etat, "focus") == 0) etat_ok = noeud->focus;
            else if (strcmp(style->etat, "actif") == 0) etat_ok = noeud->actif;
            else if (strcmp(style->etat, "désactivé") == 0 ||
                     strcmp(style->etat, "desactive") == 0) etat_ok = noeud->desactive;
            else if (strcmp(style->etat, "sélectionné") == 0 ||
                     strcmp(style->etat, "selectionne") == 0) etat_ok = noeud->selectionne;
            else if (strcmp(style->etat, "erreur") == 0) etat_ok = false;
        }
        if (!etat_ok) {
            continue;
        }
        for (size_t k = 0; k < style->nombre_declarations; k++) {
            PageAttribut *a = &style->declarations[k];

            if (a->nombre_valeurs == 1 &&
                a->valeurs[0].genre == PAGE_V_EXPRESSION) {
                Valeur v = valeur_rien();

                erreur_reinitialiser();
                if (interpreter_evaluer(a->valeurs[0].expression, rt->env, &v)) {
                    PageValeur temporaire;
                    bool convertible = true;

                    memset(&temporaire, 0, sizeof temporaire);
                    temporaire.position = a->valeurs[0].position;
                    if (v.type == V_NOMBRE) {
                        temporaire.genre = PAGE_V_NOMBRE;
                        temporaire.nombre = v.comme.nombre;
                    } else if (v.type == V_BOOLEEN) {
                        temporaire.genre = PAGE_V_BOOLEEN;
                        temporaire.booleen = v.comme.booleen;
                    } else if (v.type == V_TEXTE) {
                        temporaire.genre = PAGE_V_TEXTE;
                        temporaire.texte = page_dupliquer_n(
                            v.comme.texte.donnees, v.comme.texte.longueur);
                    } else {
                        convertible = false;
                    }
                    if (convertible) {
                        page_style_appliquer(&noeud->style, a->nom,
                                             &temporaire, 1,
                                             resoudre_theme_runtime, rt);
                        free(temporaire.texte);
                    }
                    valeur_liberer(&v);
                }
            } else {
                page_style_appliquer(&noeud->style, a->nom, a->valeurs,
                                     a->nombre_valeurs,
                                     resoudre_theme_runtime, rt);
            }
        }
    }
    for (size_t i = 0; i < n; i++) {
        page_selecteur_liberer(&cache[i]);
    }
}

static PageCibleStyle cible_depuis_noeud(PageNoeud *noeud,
                                         const PageCibleStyle *parent)
{
    PageCibleStyle c;

    memset(&c, 0, sizeof c);
    c.type = noeud->type;
    c.id = noeud->id;
    c.classes = (const char **)noeud->classes;
    c.nombre_classes = noeud->nombre_classes;
    c.survol = noeud->survol;
    c.focus = noeud->focus;
    c.actif = noeud->actif;
    c.desactive = noeud->desactive;
    c.selectionne = noeud->selectionne;
    c.parent = parent;
    return c;
}

static void calculer_styles_recursif(PageNoeud *noeud, PageRuntime *rt,
                                     const PageStyleCalcule *style_parent,
                                     const PageCibleStyle *cible_parent)
{
    PageCibleStyle cible = cible_depuis_noeud(noeud, cible_parent);

    page_style_initialiser(&noeud->style, noeud->type);
    if (style_parent != NULL) {
        page_style_heriter(&noeud->style, style_parent);
    }
    if (noeud->parent == NULL) {
        noeud->style.largeur = -1;
        noeud->style.hauteur = -1;
    }
    appliquer_style_feuille(noeud, rt, &cible);
    for (size_t i = 0; i < noeud->nombre_attributs; i++) {
        PageAttributEvalue *a = &noeud->attributs[i];

        if (page_grammaire_evenement(a->nom)) {
            continue;
        }
        appliquer_attribut_style(noeud, a, resoudre_theme_runtime, rt);
    }
    {
        const char *ton = page_noeud_texte_attribut(noeud, "ton");

        if (ton != NULL) {
            appliquer_ton(noeud, ton);
        }
    }
    if (noeud->style.largeur > noeud->style.max_largeur) {
        noeud->style.largeur = noeud->style.max_largeur;
    }
    if (noeud->style.hauteur > noeud->style.max_hauteur) {
        noeud->style.hauteur = noeud->style.max_hauteur;
    }
    for (size_t i = 0; i < noeud->nombre_enfants; i++) {
        calculer_styles_recursif(noeud->enfants[i], rt, &noeud->style, &cible);
    }
}

void page_arbre_calculer_styles(PageNoeud *noeud, PageRuntime *rt,
                                const PageStyleCalcule *style_parent)
{
    if (noeud == NULL) {
        return;
    }
    calculer_styles_recursif(noeud, rt, style_parent, NULL);
}

/* ------------------------------------------------------------------
 * Construction de l’arbre
 * ------------------------------------------------------------------ */
static uint64_t hacher(uint64_t base, const char *texte)
{
    uint64_t h = base;

    if (texte == NULL) {
        return h;
    }
    for (const unsigned char *p = (const unsigned char *)texte; *p != 0; p++) {
        h ^= *p;
        h *= 1099511628211ULL;
    }
    return h;
}

static uint64_t cle_enfant(uint64_t parent, const PageModele *modele,
                           const char *type, size_t index)
{
    uint64_t h = hacher(parent, type);

    if (modele != NULL) {
        h = hacher(h, modele->position.fichier);
        h ^= (uint64_t)modele->position.ligne * 1315423911ULL;
        h ^= (uint64_t)modele->position.colonne * 2654435761ULL;
    }
    h = hacher(h, "");
    h ^= (uint64_t)index * 1099511628211ULL;
    return h;
}

static void ajouter_enfant(PageNoeud *parent, PageNoeud *enfant)
{
    PageNoeud **nouveaux = realloc(parent->enfants,
                                   (parent->nombre_enfants + 1) * sizeof *nouveaux);

    if (nouveaux == NULL) {
        page_noeud_liberer(enfant);
        return;
    }
    parent->enfants = nouveaux;
    parent->enfants[parent->nombre_enfants++] = enfant;
}

static bool evaluer_valeur_page(PageNoeud *noeud, PageValeur *pv,
                                Environnement *env, Valeur *sortie)
{
    if (pv == NULL) {
        return false;
    }
    switch (pv->genre) {
    case PAGE_V_TEXTE:
        *sortie = valeur_texte_copie(pv->texte != NULL ? pv->texte : "");
        return true;
    case PAGE_V_MOT:
        *sortie = valeur_texte_copie(pv->texte != NULL ? pv->texte : "");
        return true;
    case PAGE_V_NOMBRE:
        *sortie = valeur_nombre(pv->nombre, pv->nombre == (double)(long long)pv->nombre);
        return true;
    case PAGE_V_BOOLEEN:
        *sortie = valeur_booleen(pv->booleen);
        return true;
    case PAGE_V_EXPRESSION: {
        Valeur v = valeur_rien();

        erreur_reinitialiser();
        if (!interpreter_evaluer(pv->expression, env, &v)) {
            page_runtime_signaler_courante(noeud->runtime, "Expression d’interface");
            return false;
        }
        *sortie = v;
        return true;
    }
    }
    return false;
}

static void ajouter_attribut(PageNoeud *noeud, const char *nom)
{
    PageAttributEvalue *nouveaux = realloc(noeud->attributs,
                                           (noeud->nombre_attributs + 1) *
                                           sizeof *nouveaux);

    if (nouveaux == NULL) {
        return;
    }
    noeud->attributs = nouveaux;
    memset(&nouveaux[noeud->nombre_attributs], 0, sizeof *nouveaux);
    nouveaux[noeud->nombre_attributs].nom = page_dupliquer(nom);
    noeud->nombre_attributs++;
}

static void evaluer_attributs(PageNoeud *noeud, PageModele *modele,
                              Environnement *env)
{
    PageRuntime *rt = noeud->runtime;
    PageDocument *doc = rt->document;

    for (size_t i = 0; i < modele->nombre_attributs; i++) {
        PageAttribut *a = &modele->attributs[i];

        ajouter_attribut(noeud, a->nom);
        {
            PageAttributEvalue *cible = &noeud->attributs[noeud->nombre_attributs - 1];

            if (page_grammaire_evenement(a->nom)) {
                if (a->nombre_valeurs >= 1 &&
                    a->valeurs[0].genre == PAGE_V_EXPRESSION) {
                    cible->expression = a->valeurs[0].expression;
                }
                continue;
            }
            cible->valeurs = calloc(a->nombre_valeurs ? a->nombre_valeurs : 1,
                                    sizeof *cible->valeurs);
            if (cible->valeurs == NULL) {
                continue;
            }
            for (size_t k = 0; k < a->nombre_valeurs; k++) {
                if (!evaluer_valeur_page(noeud, &a->valeurs[k], env,
                                         &cible->valeurs[k])) {
                    return;
                }
                cible->nombre_valeurs++;
            }
        }
    }
    (void)doc;
}

static void definir_classe_et_id(PageNoeud *noeud)
{
    const char *classe = page_noeud_texte_attribut(noeud, "classe");
    const char *id = page_noeud_texte_attribut(noeud, "id");

    if (id != NULL) {
        free(noeud->id);
        noeud->id = page_dupliquer(id);
    }
    if (classe != NULL) {
        const char *p = classe;

        while (*p != '\0') {
            const char *debut;
            size_t longueur;
            char **nouveaux;

            while (*p == ' ') {
                p++;
            }
            debut = p;
            while (*p != '\0' && *p != ' ') {
                p++;
            }
            longueur = (size_t)(p - debut);
            if (longueur == 0) {
                break;
            }
            nouveaux = realloc(noeud->classes,
                               (noeud->nombre_classes + 1) * sizeof *nouveaux);
            if (nouveaux == NULL) {
                break;
            }
            noeud->classes = nouveaux;
            noeud->classes[noeud->nombre_classes++] =
                page_dupliquer_n(debut, longueur);
        }
    }
}

PageNoeud *page_noeud_creer(PageRuntime *rt, const PageModele *modele,
                            PageNoeud *parent, PageLocaux *locaux, uint64_t cle)
{
    PageNoeud *n = calloc(1, sizeof *n);

    if (n == NULL) {
        return NULL;
    }
    n->runtime = rt;
    n->parent = parent;
    n->modele = modele;
    n->locaux = page_locaux_copier(locaux);
    n->cle = cle;
    n->type = page_dupliquer(modele != NULL ? modele->type : "page");
    n->construit = true;
    return n;
}

void page_noeud_liberer(PageNoeud *noeud)
{
    if (noeud == NULL) {
        return;
    }
    for (size_t i = 0; i < noeud->nombre_enfants; i++) {
        page_noeud_liberer(noeud->enfants[i]);
    }
    free(noeud->enfants);
    free(noeud->type);
    free(noeud->id);
    for (size_t i = 0; i < noeud->nombre_classes; i++) {
        free(noeud->classes[i]);
    }
    free(noeud->classes);
    free(noeud->texte);
    free(noeud->valeur_saisie);
    for (size_t i = 0; i < noeud->nombre_lignes; i++) {
        free(noeud->lignes[i]);
    }
    free(noeud->lignes);
    free(noeud->largeurs_lignes);
    for (size_t i = 0; i < noeud->nombre_attributs; i++) {
        free(noeud->attributs[i].nom);
        for (size_t k = 0; k < noeud->attributs[i].nombre_valeurs; k++) {
            valeur_liberer(&noeud->attributs[i].valeurs[k]);
        }
        free(noeud->attributs[i].valeurs);
    }
    free(noeud->attributs);
    page_locaux_liberer(noeud->locaux);
    free(noeud);
}

void page_arbre_liberer(PageNoeud *racine)
{
    page_noeud_liberer(racine);
}

void page_arbre_parcourir(PageNoeud *racine,
                          void (*visite)(PageNoeud *, void *), void *contexte)
{
    if (racine == NULL) {
        return;
    }
    visite(racine, contexte);
    for (size_t i = 0; i < racine->nombre_enfants; i++) {
        page_arbre_parcourir(racine->enfants[i], visite, contexte);
    }
}

PageNoeud *page_arbre_trouver_id(PageNoeud *racine, const char *id)
{
    if (racine == NULL) {
        return NULL;
    }
    if (racine->id != NULL && page_texte_egal(racine->id, id)) {
        return racine;
    }
    for (size_t i = 0; i < racine->nombre_enfants; i++) {
        PageNoeud *t = page_arbre_trouver_id(racine->enfants[i], id);

        if (t != NULL) {
            return t;
        }
    }
    return NULL;
}

PageNoeud *page_arbre_trouver_cle(PageNoeud *racine, uint64_t cle)
{
    if (racine == NULL) {
        return NULL;
    }
    if (racine->cle == cle) {
        return racine;
    }
    for (size_t i = 0; i < racine->nombre_enfants; i++) {
        PageNoeud *t = page_arbre_trouver_cle(racine->enfants[i], cle);

        if (t != NULL) {
            return t;
        }
    }
    return NULL;
}

static bool construire_liste(PageRuntime *rt, PageNoeud *parent,
                             PageModele **modeles, size_t nombre,
                             Environnement *env, PageLocaux *locaux,
                             uint64_t prefixe);

static bool construire_noeud(PageRuntime *rt, PageNoeud *parent,
                             PageModele *modele, Environnement *env,
                             PageLocaux *locaux, uint64_t cle, size_t index)
{
    PageNoeud *n;

    if (modele->genre == PAGE_N_SI) {
        Valeur condition = valeur_rien();
        bool vrai;

        erreur_reinitialiser();
        if (!interpreter_evaluer(modele->condition, env, &condition)) {
            page_runtime_signaler_courante(rt, "Condition de rendu");
            return false;
        }
        vrai = page_valeur_est_vraie(&condition);
        valeur_liberer(&condition);
        {
            PageModele **liste = vrai ? modele->enfants : modele->sinon;
            size_t nb = vrai ? modele->nombre_enfants : modele->nombre_sinon;

            return construire_liste(rt, parent, liste, nb, env, locaux,
                                    hacher(cle, vrai ? "alors" : "sinon"));
        }
    }
    if (modele->genre == PAGE_N_POUR) {
        Valeur iterable = valeur_rien();
        bool ok = true;
        size_t index_iteration = 0;

        erreur_reinitialiser();
        if (!interpreter_evaluer(modele->iterable, env, &iterable)) {
            page_runtime_signaler_courante(rt, "Boucle de rendu");
            return false;
        }
        {
            Environnement *boucle = interpreter_portee_creer(env);

            if (boucle == NULL) {
                valeur_liberer(&iterable);
                return false;
            }
            interpreter_portee_definir(boucle, modele->variable, valeur_rien(), true);
            if (iterable.type == V_LISTE) {
                size_t taille = liste_taille(iterable.comme.objet);

                for (size_t i = 0; i < taille && ok; i++) {
                    Valeur element = liste_obtenir(iterable.comme.objet, i);
                    PageLocaux *locaux_iteration;
                    uint64_t cle_iteration;

                    interpreter_portee_affecter(boucle, modele->variable,
                                                valeur_copier(element));
                    locaux_iteration = page_locaux_ajouter(locaux, modele->variable,
                                                          &element);
                    cle_iteration = hacher(cle, modele->variable) ^
                                    (uint64_t)i * 2246822519ULL;
                    ok = construire_liste(rt, parent, modele->enfants,
                                          modele->nombre_enfants, boucle,
                                          locaux_iteration, cle_iteration);
                    page_locaux_liberer(locaux_iteration);
                    valeur_liberer(&element);
                    index_iteration++;
                }
            } else if (iterable.type == V_TEXTE) {
                size_t longueur = utf8_longueur(iterable.comme.texte.donnees);

                for (size_t i = 0; i < longueur && ok; i++) {
                    size_t debut = utf8_octets(iterable.comme.texte.donnees, i);
                    size_t fin = utf8_octets(iterable.comme.texte.donnees, i + 1);
                    Valeur element = valeur_texte(iterable.comme.texte.donnees + debut,
                                                  fin - debut);
                    PageLocaux *locaux_iteration;
                    uint64_t cle_iteration;

                    interpreter_portee_affecter(boucle, modele->variable,
                                                valeur_copier(element));
                    locaux_iteration = page_locaux_ajouter(locaux, modele->variable,
                                                          &element);
                    cle_iteration = hacher(cle, modele->variable) ^
                                    (uint64_t)i * 2246822519ULL;
                    ok = construire_liste(rt, parent, modele->enfants,
                                          modele->nombre_enfants, boucle,
                                          locaux_iteration, cle_iteration);
                    page_locaux_liberer(locaux_iteration);
                    valeur_liberer(&element);
                    index_iteration++;
                }
            } else {
                page_runtime_signaler(rt, modele->position,
                                    "« pour chaque » ne peut parcourir qu’une liste "
                                    "ou une chaîne.");
                ok = false;
            }
            interpreter_portee_liberer(boucle);
        }
        valeur_liberer(&iterable);
        (void)index_iteration;
        return ok;
    }

    if (modele->genre == PAGE_N_UTILISER) {
        const PageComposant *composant =
            page_document_composant(rt->document, modele->composant);
        PageNoeud *groupe;

        if (composant == NULL) {
            page_runtime_signaler(rt, modele->position,
                                "Le composant « %s » n’est pas déclaré.",
                                modele->composant);
            return false;
        }
        groupe = page_noeud_creer(rt, modele, parent, locaux, cle);
        if (groupe == NULL) {
            return false;
        }
        free(groupe->type);
        groupe->type = page_dupliquer("composant");
        groupe->nombre_classes = 0;
        ajouter_enfant(parent, groupe);
        if (composant->nombre_parametres != modele->nombre_arguments) {
            page_runtime_signaler(rt, modele->position,
                                "Le composant « %s » attend %zu argument(s), "
                                "mais en reçoit %zu.",
                                modele->composant, composant->nombre_parametres,
                                modele->nombre_arguments);
            return false;
        }
        {
            Environnement *portee = interpreter_portee_creer(env);
            PageLocaux *locaux_composant = locaux;
            bool ok = true;

            if (portee == NULL) {
                return false;
            }
            for (size_t i = 0; i < modele->nombre_arguments && ok; i++) {
                Valeur v = valeur_rien();

                if (!evaluer_valeur_page(groupe, &modele->arguments[i], env, &v)) {
                    ok = false;
                    break;
                }
                interpreter_portee_definir(portee,
                                           composant->parametres[i].nom,
                                           valeur_copier(v), false);
                locaux_composant = page_locaux_ajouter(locaux_composant,
                                                       composant->parametres[i].nom,
                                                       &v);
                valeur_liberer(&v);
            }
            if (ok) {
                ok = construire_liste(rt, groupe, composant->corps,
                                      composant->nombre_corps, portee,
                                      locaux_composant, hacher(cle, "composant"));
            }
            page_locaux_liberer(locaux_composant);
            interpreter_portee_liberer(portee);
            return ok;
        }
    }

    /* Élément */
    n = page_noeud_creer(rt, modele, parent, locaux, cle);
    if (n == NULL) {
        return false;
    }
    if (modele->contenu != NULL) {
        Valeur v = valeur_rien();

        if (!evaluer_valeur_page(n, modele->contenu, env, &v)) {
            page_noeud_liberer(n);
            return false;
        }
        n->texte = page_valeur_vers_affichage(&v);
        n->a_texte = n->texte != NULL;
        valeur_liberer(&v);
    }
    evaluer_attributs(n, modele, env);
    if (n->texte == NULL) {
        const Valeur *v = page_noeud_attribut(n, "texte");
        if (v != NULL) {
            n->texte = page_valeur_vers_affichage(v);
            n->a_texte = n->texte != NULL;
        }
    }
    definir_classe_et_id(n);
    if (page_noeud_bool_attribut(n, "désactivé") ||
        page_noeud_bool_attribut(n, "desactive")) {
        n->desactive = true;
    }
    ajouter_enfant(parent, n);
    if (page_grammaire_element(n->type) == PAGE_ELEMENT_CONTENEUR) {
        if (!construire_liste(rt, n, modele->enfants, modele->nombre_enfants,
                              env, locaux, cle)) {
            return false;
        }
    }
    n->empreinte = hacher(cle, n->type);
    n->empreinte = hacher(n->empreinte, n->texte != NULL ? n->texte : "");
    for (size_t i = 0; i < n->nombre_attributs; i++) {
        char *v = NULL;

        n->empreinte = hacher(n->empreinte, n->attributs[i].nom);
        if (n->attributs[i].nombre_valeurs > 0) {
            v = page_valeur_vers_affichage(&n->attributs[i].valeurs[0]);
            n->empreinte = hacher(n->empreinte, v);
            free(v);
        }
    }
    n->empreinte ^= (uint64_t)(n->nombre_enfants + 1) * 0x9E3779B97F4A7C15ULL;
    return true;
}

static bool construire_liste(PageRuntime *rt, PageNoeud *parent,
                             PageModele **modeles, size_t nombre,
                             Environnement *env, PageLocaux *locaux,
                             uint64_t prefixe)
{
    for (size_t i = 0; i < nombre; i++) {
        PageModele *modele = modeles[i];
        uint64_t cle = cle_enfant(prefixe, modele, modele->type != NULL
                                                     ? modele->type : "si",
                                  i);

        if (!construire_noeud(rt, parent, modele, env, locaux, cle, i)) {
            return false;
        }
    }
    return true;
}

/* ------------------------------------------------------------------
 * Thème
 * ------------------------------------------------------------------ */
const char *page_runtime_theme_valeur(const PageRuntime *rt, const char *cle)
{
    const PageTheme *theme;

    if (rt == NULL || cle == NULL) {
        return NULL;
    }
    theme = rt->theme;
    if (theme == NULL && rt->document != NULL && rt->document->nombre_themes > 0) {
        theme = &rt->document->themes[0];
    }
    if (theme == NULL) {
        return NULL;
    }
    for (size_t i = 0; i < theme->nombre_entrees; i++) {
        PageAttribut *a = &theme->entrees[i];

        if (!page_texte_egal(a->nom, cle) || a->nombre_valeurs == 0) {
            continue;
        }
        if (a->valeurs[0].genre != PAGE_V_TEXTE && a->valeurs[0].genre != PAGE_V_MOT) {
            return NULL;
        }
        if (a->valeurs[0].texte != NULL && a->valeurs[0].texte[0] == '@') {
            return page_runtime_theme_valeur(rt, a->valeurs[0].texte + 1);
        }
        return a->valeurs[0].texte;
    }
    return NULL;
}

/* ------------------------------------------------------------------
 * Accesseurs
 * ------------------------------------------------------------------ */
const char *page_runtime_titre(const PageRuntime *rt)
{
    return rt != NULL ? rt->titre : NULL;
}

const char *page_runtime_source(const PageRuntime *rt)
{
    return rt != NULL ? rt->source : NULL;
}

const char *page_runtime_message_erreur(const PageRuntime *rt)
{
    return rt != NULL ? rt->erreur : NULL;
}

const char *page_runtime_theme(const PageRuntime *rt)
{
    if (rt == NULL || rt->theme == NULL) {
        return NULL;
    }
    return rt->theme->nom;
}

const PageDocument *page_runtime_document(const PageRuntime *rt)
{
    return rt != NULL ? rt->document : NULL;
}

PageNoeud *page_runtime_racine(PageRuntime *rt)
{
    return rt != NULL ? rt->racine : NULL;
}

void page_runtime_definir_taille(PageRuntime *rt, double largeur, double hauteur)
{
    if (rt == NULL) {
        return;
    }
    if (largeur != rt->largeur || hauteur != rt->hauteur) {
        rt->largeur = largeur < 1 ? 1 : largeur;
        rt->hauteur = hauteur < 1 ? 1 : hauteur;
        rt->disposition_sale = true;
        rt->dessin_sale = true;
    }
}

double page_runtime_largeur(const PageRuntime *rt)
{
    return rt != NULL ? rt->largeur : 0;
}

double page_runtime_hauteur(const PageRuntime *rt)
{
    return rt != NULL ? rt->hauteur : 0;
}

double page_runtime_temps(const PageRuntime *rt)
{
    return rt != NULL ? rt->temps : 0;
}

size_t page_runtime_nombre_etats(const PageRuntime *rt)
{
    return rt != NULL ? rt->nombre_etats : 0;
}

const char *page_runtime_nom_etat(const PageRuntime *rt, size_t index)
{
    return rt != NULL && index < rt->nombre_etats ? rt->etats[index].nom : NULL;
}

char *page_runtime_valeur_etat(const PageRuntime *rt, size_t index)
{
    Valeur v = valeur_rien();
    char *texte;

    if (rt == NULL || index >= rt->nombre_etats || rt->env == NULL) {
        return NULL;
    }
    if (!interpreter_portee_lire(rt->env, rt->etats[index].nom, &v)) {
        return page_dupliquer("");
    }
    texte = page_valeur_vers_affichage(&v);
    valeur_liberer(&v);
    return texte;
}

size_t page_runtime_nombre_noeuds(const PageNoeud *racine)
{
    size_t n = 1;

    if (racine == NULL) {
        return 0;
    }
    for (size_t i = 0; i < racine->nombre_enfants; i++) {
        n += page_runtime_nombre_noeuds(racine->enfants[i]);
    }
    return n;
}

const char *page_runtime_route(const PageRuntime *rt)
{
    return rt != NULL ? rt->route : NULL;
}

/* ------------------------------------------------------------------
 * Navigation et construction
 * ------------------------------------------------------------------ */
static const PageVue *vue_pour_route(PageRuntime *rt, const char *chemin)
{
    for (size_t i = 0; i < rt->document->nombre_routes; i++) {
        if (page_texte_egal(rt->document->routes[i].chemin, chemin)) {
            return page_document_vue(rt->document,
                                     rt->document->routes[i].vue);
        }
    }
    return NULL;
}

static const PageVue *vue_initiale(PageRuntime *rt, char **route)
{
    PageDocument *doc = rt->document;

    if (doc->nombre_routes > 0) {
        const char *choix = doc->routes[0].chemin;

        for (size_t i = 0; i < doc->nombre_routes; i++) {
            if (page_texte_egal(doc->routes[i].chemin, "/")) {
                choix = "/";
                break;
            }
        }
        *route = page_dupliquer(choix);
        return page_document_vue(doc, doc->routes[0].chemin != NULL
                                         ? (page_texte_egal(choix, "/")
                                                ? doc->routes[0].vue
                                                : doc->routes[0].vue)
                                         : NULL);
    }
    return NULL;
}

static const PageVue *vue_courante(PageRuntime *rt)
{
    if (rt->document == NULL) {
        return NULL;
    }
    if (rt->route != NULL) {
        const PageVue *vue = vue_pour_route(rt, rt->route);

        if (vue != NULL) {
            return vue;
        }
    }
    return NULL;
}

void page_arbre_marquer_sale(PageNoeud *noeud)
{
    if (noeud == NULL) {
        return;
    }
    noeud->sale_style = true;
    noeud->sale_disposition = true;
    noeud->sale_dessin = true;
    for (size_t i = 0; i < noeud->nombre_enfants; i++) {
        page_arbre_marquer_sale(noeud->enfants[i]);
    }
}

/* Longueur du texte réellement éditable d’un champ : état lié, saisie en
 * cours, attribut « valeur ». Jamais l’étiquette (« texte »), qui est
 * dessinée à part et sert de nom au champ. */
static size_t longueur_editable(PageRuntime *rt, PageNoeud *n)
{
    const char *lie = page_noeud_texte_attribut(n, "lié");

    if (lie == NULL) {
        lie = page_noeud_texte_attribut(n, "lie");
    }
    if (lie != NULL) {
        Valeur v = valeur_rien();

        if (interpreter_portee_lire(rt->env, lie, &v)) {
            char *texte = page_valeur_vers_affichage(&v);
            size_t longueur = page_utf8_longueur(texte != NULL ? texte : "");

            free(texte);
            valeur_liberer(&v);
            return longueur;
        }
    }
    if (n->valeur_saisie != NULL) {
        return page_utf8_longueur(n->valeur_saisie);
    }
    {
        const Valeur *v = page_noeud_attribut(n, "valeur");

        if (v != NULL) {
            char *texte = page_valeur_vers_affichage(v);
            size_t longueur = page_utf8_longueur(texte != NULL ? texte : "");

            free(texte);
            return longueur;
        }
    }
    return 0;
}

static void restaurer_focus(PageRuntime *rt, PageNoeud *racine)
{
    if (rt->cle_focus != 0) {
        PageNoeud *n = page_arbre_trouver_cle(racine, rt->cle_focus);

        if (n != NULL) {
            size_t longueur = longueur_editable(rt, n);

            n->focus = true;
            n->curseur = rt->curseur_focus < longueur ? rt->curseur_focus
                                                      : longueur;
            n->ancre = rt->ancre_focus;
            rt->focus = n;
        } else {
            rt->focus = NULL;
            rt->cle_focus = 0;
        }
    }
}

/* Saisies en cours, conservées d’une reconstruction à l’autre : un champ
 * déclaratif n’a pas d’état, sa valeur vit sur le nœud et doit survivre
 * au rendu suivant. */
typedef struct {
    uint64_t cle;
    char *valeur;
} PageSaisie;

static void saisies_collecter(PageNoeud *noeud, PageSaisie **table,
                              size_t *nombre, size_t *capacite)
{
    if (noeud == NULL) {
        return;
    }
    if (noeud->valeur_saisie != NULL) {
        if (*nombre == *capacite) {
            size_t nouvelle = *capacite == 0 ? 8 : *capacite * 2;
            PageSaisie *nouveaux = realloc(*table, nouvelle * sizeof *nouveaux);

            if (nouveaux == NULL) {
                return;
            }
            *table = nouveaux;
            *capacite = nouvelle;
        }
        (*table)[*nombre].cle = noeud->cle;
        (*table)[*nombre].valeur = page_dupliquer(noeud->valeur_saisie);
        (*nombre)++;
    }
    for (size_t i = 0; i < noeud->nombre_enfants; i++) {
        saisies_collecter(noeud->enfants[i], table, nombre, capacite);
    }
}

static void saisies_appliquer(PageNoeud *racine, PageSaisie *table,
                              size_t nombre)
{
    for (size_t i = 0; i < nombre; i++) {
        PageNoeud *noeud = page_arbre_trouver_cle(racine, table[i].cle);

        if (noeud != NULL) {
            page_noeud_definir_saisie(noeud, table[i].valeur);
        }
        free(table[i].valeur);
    }
    free(table);
}

void page_runtime_construire(PageRuntime *rt)
{
    PageNoeud *ancien = rt->racine;
    PageSaisie *saisies = NULL;
    size_t nombre_saisies = 0;
    size_t capacite_saisies = 0;
    PageNoeud *racine;
    const PageVue *vue;
    Environnement *env;
    PageLocaux *locaux = NULL;

    if (rt->document == NULL || rt->env == NULL) {
        return;
    }
    if (rt->racine != NULL) {
        rt->cle_focus = rt->focus != NULL ? rt->focus->cle : 0;
        rt->curseur_focus = rt->focus != NULL ? rt->focus->curseur : 0;
        rt->ancre_focus = rt->focus != NULL ? rt->focus->ancre : 0;
    }
    racine = page_noeud_creer(rt, NULL, NULL, NULL, 0);
    if (racine == NULL) {
        return;
    }
    free(racine->type);
    racine->type = page_dupliquer("page");
    rt->racine = racine;

    env = interpreter_portee_creer(rt->env);
    if (env == NULL) {
        return;
    }
    vue = vue_courante(rt);
    if (vue != NULL) {
        construire_liste(rt, racine, vue->racine, vue->nombre_racine, env,
                         locaux, 0x51ED270BULL);
    } else if (rt->document->nombre_racine > 0) {
        construire_liste(rt, racine, rt->document->racine,
                         rt->document->nombre_racine, env, locaux, 0x51ED270BULL);
    } else if (rt->document->nombre_vues > 0) {
        construire_liste(rt, racine, rt->document->vues[0].racine,
                         rt->document->vues[0].nombre_racine, env, locaux,
                         0x51ED270BULL);
    }
    interpreter_portee_liberer(env);

    if (ancien != NULL) {
        saisies_collecter(ancien, &saisies, &nombre_saisies, &capacite_saisies);
    }

    if (rt->erreur == NULL) {
        page_arbre_calculer_styles(racine, rt, NULL);
        /* La saisie doit être en place avant le focus : le curseur est
         * recalé sur la longueur du texte, qui vient d’être restauré. */
        saisies_appliquer(racine, saisies, nombre_saisies);
        saisies = NULL;
        restaurer_focus(rt, racine);
        rt->disposition_sale = true;
        rt->dessin_sale = true;
        rt->arbre_sale = false;
    }
    if (ancien != NULL) {
        page_arbre_liberer(ancien);
    }
    if (saisies != NULL) {
        for (size_t i = 0; i < nombre_saisies; i++) {
            free(saisies[i].valeur);
        }
        free(saisies);
    }
}

bool page_runtime_naviguer(PageRuntime *rt, const char *chemin)
{
    if (rt == NULL || rt->document == NULL || chemin == NULL) {
        return false;
    }
    if (vue_pour_route(rt, chemin) == NULL) {
        return false;
    }
    free(rt->route);
    rt->route = page_dupliquer(chemin);
    rt->cle_focus = 0;
    rt->focus = NULL;
    page_runtime_construire(rt);
    if (rt->hote.route_changee != NULL) {
        rt->hote.route_changee(rt->hote.contexte, chemin);
    }
    return rt->erreur == NULL;
}

/* ------------------------------------------------------------------
 * Chargement
 * ------------------------------------------------------------------ */
static void choisir_theme(PageRuntime *rt)
{
    PageDocument *doc = rt->document;

    rt->theme = doc->nombre_themes > 0 ? &doc->themes[0] : NULL;
    if (doc->theme != NULL) {
        for (size_t i = 0; i < doc->nombre_themes; i++) {
            if (page_texte_egal(doc->themes[i].nom, doc->theme)) {
                rt->theme = &doc->themes[i];
                break;
            }
        }
    }
}

static bool executer_fonctions_page(PageRuntime *rt)
{
    if (rt->document->nombre_fonctions == 0) {
        return true;
    }
    erreur_reinitialiser();
    if (!interpreter_executer_bloc(rt->document->fonctions,
                                   rt->document->nombre_fonctions, rt->env)) {
        page_runtime_signaler_courante(rt, "Déclaration de fonction de page");
        return false;
    }
    return true;
}

/* ------------------------------------------------------------------
 * Modules : inclure « chemin.lucp »
 * ------------------------------------------------------------------ */
static char *repertoire_de(const char *fichier)
{
    const char *barre;
    char *repertoire;

    if (fichier == NULL) {
        return page_dupliquer(".");
    }
    barre = strrchr(fichier, '/');
    if (barre == NULL) {
        return page_dupliquer(".");
    }
    if (barre == fichier) {
        return page_dupliquer("/");
    }
    repertoire = page_dupliquer_n(fichier, (size_t)(barre - fichier));
    return repertoire;
}

static char *concatener_chemin(const char *a, const char *b);

static char *joindre_chemin(const char *base, const char *relatif)
{
    char *resultat;

    if (relatif == NULL) {
        return NULL;
    }
    if (relatif[0] == '/') {
        return page_dupliquer(relatif);
    }
    resultat = concatener_chemin(base, relatif);
    return resultat;
}

static char *concatener_chemin(const char *a, const char *b)
{
    size_t la = a != NULL ? strlen(a) : 0;
    size_t lb = b != NULL ? strlen(b) : 0;
    bool barre = la > 0 && a[la - 1] == '/';
    char *r = malloc(la + lb + (barre ? 1 : 2));

    if (r == NULL) {
        return NULL;
    }
    if (la > 0) memcpy(r, a, la);
    if (!barre) {
        r[la++] = '/';
    }
    if (lb > 0) memcpy(r + la, b, lb);
    r[la + lb] = '\0';
    return r;
}

static bool nom_composant_existe(const PageDocument *d, const char *nom)
{
    return page_document_composant(d, nom) != NULL;
}

static bool fusionner_document(PageRuntime *rt, PageDocument *cible,
                               PageDocument *source)
{
    for (size_t i = 0; i < source->nombre_composants; i++) {
        if (nom_composant_existe(cible, source->composants[i].nom)) {
            page_runtime_signaler(rt, source->composants[i].position,
                                  "Le composant « %s » est déclaré deux fois.",
                                  source->composants[i].nom);
            return false;
        }
    }
    for (size_t i = 0; i < source->nombre_etats; i++) {
        for (size_t k = 0; k < cible->nombre_etats; k++) {
            if (page_texte_egal(cible->etats[k].nom, source->etats[i].nom)) {
                page_runtime_signaler(rt, source->etats[i].position,
                                      "L’état « %s » est déclaré deux fois.",
                                      source->etats[i].nom);
                return false;
            }
        }
    }

#define FUSIONNER(champ, nombre, type)                                        \
    do {                                                                      \
        if (source->nombre > 0) {                                             \
            size_t total = cible->nombre + source->nombre;                    \
            type *nouveaux = realloc(cible->champ, total * sizeof *nouveaux); \
            if (nouveaux == NULL) {                                           \
                return false;                                                 \
            }                                                                 \
            memcpy(nouveaux + cible->nombre, source->champ,                   \
                   source->nombre * sizeof *nouveaux);                        \
            cible->champ = nouveaux;                                          \
            cible->nombre = total;                                            \
            source->champ = NULL;                                             \
            source->nombre = 0;                                               \
        }                                                                     \
    } while (0)

    FUSIONNER(composants, nombre_composants, PageComposant);
    FUSIONNER(styles, nombre_styles, PageStyle);
    FUSIONNER(themes, nombre_themes, PageTheme);
    FUSIONNER(vues, nombre_vues, PageVue);
    FUSIONNER(routes, nombre_routes, PageRoute);
    FUSIONNER(etats, nombre_etats, PageEtat);
    FUSIONNER(fonctions, nombre_fonctions, Instruction *);
#undef FUSIONNER
    return true;
}

static bool charger_inclusions(PageRuntime *rt, PageDocument *document,
                               const char *fichier, char **pile,
                               size_t profondeur)
{
    char *base;

    if (document->nombre_inclusions == 0) {
        return true;
    }
    if (rt->hote.origine != NULL && !rt->hote.autoriser_fichiers) {
        page_runtime_signaler(rt, document->position,
                              "Une page distante ne peut pas inclure de fichier local.");
        return false;
    }
    if (profondeur > 16) {
        page_runtime_signaler(rt, document->position,
                              "Profondeur d’inclusion dépassée (16).");
        return false;
    }
    base = repertoire_de(fichier);
    for (size_t i = 0; i < document->nombre_inclusions; i++) {
        char *chemin = joindre_chemin(base, document->inclusions[i]);
        char *canonique = NULL;
        char *source = NULL;
        size_t taille = 0;
        PageDocument *inclus;

        if (chemin == NULL) {
            free(base);
            return false;
        }
        {
            char resolution[4096];

            if (realpath(chemin, resolution) != NULL) {
                canonique = page_dupliquer(resolution);
            } else {
                canonique = page_dupliquer(chemin);
            }
        }
        for (size_t k = 0; k < profondeur; k++) {
            if (page_texte_egal(pile[k], canonique)) {
                page_runtime_signaler(rt, document->position,
                                      "Cycle d’inclusion détecté autour de « %s ».",
                                      canonique);
                free(chemin);
                free(canonique);
                free(base);
                return false;
            }
        }
        source = page_lire_fichier(canonique, &taille);
        if (source == NULL) {
            page_runtime_signaler(rt, document->position,
                                  "Module introuvable : « %s ».", canonique);
            free(chemin);
            free(canonique);
            free(base);
            return false;
        }
        inclus = page_analyser_source(source, canonique);
        free(source);
        if (inclus == NULL) {
            Position pos = erreur_position_courante();

            page_runtime_signaler(rt, pos,
                                  "Module « %s » invalide : %s", canonique,
                                  erreur_message_courant());
            free(chemin);
            free(canonique);
            free(base);
            return false;
        }
        pile[profondeur] = canonique;
        if (!charger_inclusions(rt, inclus, canonique, pile, profondeur + 1) ||
            !fusionner_document(rt, document, inclus)) {
            page_document_liberer(inclus);
            free(chemin);
            free(base);
            return false;
        }
        page_document_liberer(inclus);
        free(chemin);
    }
    free(base);
    return true;
}

bool page_document_inclure_modules(PageRuntime *rt, PageDocument *document,
                                   const char *fichier)
{
    char *pile[18];

    return charger_inclusions(rt, document, fichier, pile, 0);
}

bool page_runtime_charger_source(PageRuntime *rt, const char *source,
                                 const char *fichier)
{
    PageDocument *doc;

    if (rt == NULL || source == NULL) {
        return false;
    }
    reinitialiser(rt);
    rt->source = page_dupliquer(source);
    rt->fichier = page_dupliquer(fichier != NULL ? fichier : "<page>");

    erreur_reinitialiser();
    doc = page_analyser_auto(source, rt->fichier);
    if (doc == NULL) {
        page_runtime_signaler_courante(rt, "Analyse de la page");
        if (rt->erreur == NULL) {
            page_runtime_signaler(rt, (Position){rt->fichier, 0, 0},
                                "La page n’a pas pu être analysée.");
        }
        return false;
    }
    rt->document = doc;
    rt->titre = page_dupliquer(doc->titre);
    {
        char *pile[18];
        if (!charger_inclusions(rt, doc, rt->fichier, pile, 0)) {
            return false;
        }
    }

    interpreter_session_ouvrir();
    rt->env = interpreter_portee_creer(environnement_global());
    if (rt->env == NULL) {
        page_runtime_signaler(rt, doc->position, "Mémoire insuffisante.");
        return false;
    }
    g_runtime = rt;
    installer_natifs(rt);
    choisir_theme(rt);

    if (!executer_fonctions_page(rt)) {
        return false;
    }
    if (!page_etats_charger(rt)) {
        return false;
    }
    {
        char *route = NULL;

        if (doc->nombre_routes > 0) {
            route = page_dupliquer(doc->routes[0].chemin);
            for (size_t i = 0; i < doc->nombre_routes; i++) {
                if (page_texte_egal(doc->routes[i].chemin, "/")) {
                    free(route);
                    route = page_dupliquer("/");
                    break;
                }
            }
        }
        rt->route = route;
        (void)vue_initiale;
    }
    page_runtime_construire(rt);
    if (rt->erreur != NULL) {
        return false;
    }
    return page_runtime_demarrer(rt);
}

bool page_runtime_charger_fichier(PageRuntime *rt, const char *chemin)
{
    size_t taille = 0;
    char *source;
    bool ok;

    if (rt == NULL || chemin == NULL) {
        return false;
    }
    source = page_lire_fichier(chemin, &taille);
    if (source == NULL) {
        page_runtime_signaler(rt, (Position){chemin, 0, 0},
                            "Le fichier « %s » est introuvable.", chemin);
        return false;
    }
    (void)taille;
    ok = page_runtime_charger_source(rt, source, chemin);
    free(source);
    return ok;
}

bool page_runtime_demarrer(PageRuntime *rt)
{
    bool ancien_instantane = false;

    if (rt == NULL || rt->document == NULL || rt->en_cours) {
        return rt != NULL && rt->erreur == NULL;
    }
    rt->en_cours = true;
    if (rt->document->nombre_demarrage > 0) {
        erreur_reinitialiser();
        if (!interpreter_executer_bloc(rt->document->demarrage,
                                       rt->document->nombre_demarrage, rt->env)) {
            page_runtime_signaler_courante(rt, "Au démarrage");
            return false;
        }
    }
    page_etats_recalculer_derives(rt);
    for (size_t i = 0; i < rt->nombre_etats; i++) {
        Valeur v = valeur_rien();

        if (interpreter_portee_lire(rt->env, rt->etats[i].nom, &v)) {
            if (rt->instantane != NULL &&
                !valeurs_egales(&v, &rt->instantane[i])) {
                ancien_instantane = true;
            }
            valeur_liberer(&v);
        }
    }
    if (ancien_instantane) {
        page_runtime_construire(rt);
    }
    page_etats_instantane(rt);
    return rt->erreur == NULL;
}

void page_runtime_arreter(PageRuntime *rt)
{
    if (rt == NULL || !rt->en_cours) {
        return;
    }
    if (rt->document != NULL && rt->document->nombre_demontage > 0 &&
        rt->env != NULL) {
        erreur_reinitialiser();
        interpreter_executer_bloc(rt->document->demontage,
                                  rt->document->nombre_demontage, rt->env);
    }
    rt->en_cours = false;
}


/* ------------------------------------------------------------------
 * Horloge et minuteries
 * ------------------------------------------------------------------ */
bool page_runtime_diffuser_etats(PageRuntime *rt)
{
    bool change = false;

    for (size_t i = 0; i < rt->nombre_etats; i++) {
        Valeur v = valeur_rien();

        if (!interpreter_portee_lire(rt->env, rt->etats[i].nom, &v)) {
            continue;
        }
        if (rt->instantane != NULL && !valeur_egale(&v, &rt->instantane[i])) {
            valeur_liberer(&rt->instantane[i]);
            rt->instantane[i] = valeur_copier(v);
            change = true;
        }
        valeur_liberer(&v);
    }
    if (change) {
        page_etats_recalculer_derives(rt);
        rt->arbre_sale = true;
        rt->disposition_sale = true;
        rt->dessin_sale = true;
    }
    return change;
}

bool page_runtime_avancer(PageRuntime *rt, double millisecondes)
{
    bool change = false;

    if (rt == NULL || rt->env == NULL) {
        return false;
    }
    rt->temps += millisecondes;
    for (int tour = 0; tour < 100; tour++) {
        bool execute = false;

        for (size_t i = 0; i < rt->nombre_minuteries; i++) {
            PageMinuterie *m = &rt->minuteries[i];

            if (m->prochaine <= rt->temps) {
                Valeur resultat;
                Position pos = {rt->fichier, 0, 0};

                g_runtime = rt;
                erreur_reinitialiser();
                resultat = interpreter_appeler_valeur(m->fonction, NULL, 0, pos);
                valeur_liberer(&resultat);
                m->prochaine += m->intervalle;
                execute = true;
                change = true;
                if (rt->erreur != NULL) {
                    return change;
                }
            }
        }
        if (!execute) {
            break;
        }
        if (page_runtime_diffuser_etats(rt)) {
            change = true;
        }
    }
    if (rt->arbre_sale) {
        page_runtime_construire(rt);
    }
    return change;
}

bool page_runtime_est_anime(const PageRuntime *rt)
{
    return rt != NULL && rt->nombre_minuteries > 0;
}

bool page_runtime_est_sale(const PageRuntime *rt)
{
    return rt != NULL && (rt->arbre_sale || rt->disposition_sale || rt->dessin_sale);
}

void page_runtime_marquer_propre(PageRuntime *rt)
{
    if (rt != NULL) {
        rt->arbre_sale = false;
        rt->disposition_sale = false;
        rt->dessin_sale = false;
    }
}
