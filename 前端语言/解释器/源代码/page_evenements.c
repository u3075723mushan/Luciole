/* ============================================================
 * page_evenements.c —— interaction, focus, édition, état réactif
 *
 * La logique métier reste écrite en Luciole : ce module ne fait que
 * router les événements, mettre à jour les états et demander la
 * reconstruction ou le redessin.
 * ============================================================ */

#include "page_runtime.h"

#include "interpreteur.h"
#include "page_grammaire.h"
#include "page_formats.h"
#include "page_json.h"
#include "page_runtime_interne.h"
#include "page_util.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Codes de touches indépendants de la plateforme. */
enum {
    TOUCHE_RETOUR = 8,
    TOUCHE_TABULATION = 9,
    TOUCHE_ENTREE = 13,
    TOUCHE_ECHAP = 27,
    TOUCHE_FIN = 35,
    TOUCHE_DEBUT = 36,
    TOUCHE_GAUCHE = 37,
    TOUCHE_HAUT = 38,
    TOUCHE_DROITE = 39,
    TOUCHE_BAS = 40,
    TOUCHE_SUPPR = 46
};

/* ------------------------------------------------------------------
 * Valeur éditable d’un nœud
 * ------------------------------------------------------------------ */
static const char *nom_lie(const PageNoeud *noeud)
{
    return page_noeud_texte_attribut(noeud, "lié") != NULL
               ? page_noeud_texte_attribut(noeud, "lié")
               : page_noeud_texte_attribut(noeud, "lie");
}

const char *page_noeud_saisie(const PageNoeud *noeud)
{
    return noeud != NULL ? noeud->valeur_saisie : NULL;
}

void page_noeud_definir_saisie(PageNoeud *noeud, const char *texte)
{
    if (noeud == NULL) {
        return;
    }
    free(noeud->valeur_saisie);
    noeud->valeur_saisie = texte != NULL ? page_dupliquer(texte) : NULL;
}

static char *valeur_editable(PageNoeud *noeud)
{
    const char *lie = nom_lie(noeud);

    if (lie == NULL && noeud->valeur_saisie != NULL) {
        return page_dupliquer(noeud->valeur_saisie);
    }

    if (lie != NULL) {
        Valeur v = valeur_rien();

        if (interpreter_portee_lire(noeud->runtime->env, lie, &v)) {
            char *texte = page_valeur_vers_affichage(&v);

            valeur_liberer(&v);
            return texte;
        }
    }
    {
        const Valeur *v = page_noeud_attribut(noeud, "valeur");

        if (v != NULL) {
            return page_valeur_vers_affichage(v);
        }
    }
    /* Un champ déclaratif démarre vide : « texte » est son étiquette,
     * dessinée à part, pas sa valeur. */
    if (page_noeud_est_editable(noeud)) {
        return page_dupliquer("");
    }
    return page_dupliquer(noeud->texte != NULL ? noeud->texte : "");
}

bool page_noeud_est_editable(const PageNoeud *noeud)
{
    if (noeud == NULL || noeud->desactive) {
        return false;
    }
    return page_texte_egal(noeud->type, "champ") ||
           page_texte_egal(noeud->type, "champ_secret") ||
           page_texte_egal(noeud->type, "zone_texte");
}

static bool est_focusable(const PageNoeud *noeud)
{
    if (noeud == NULL || noeud->desactive || !noeud->style.visible) {
        return false;
    }
    return page_noeud_est_editable(noeud) ||
           page_texte_egal(noeud->type, "bouton") ||
           page_texte_egal(noeud->type, "case") ||
           page_texte_egal(noeud->type, "radio") ||
           page_texte_egal(noeud->type, "interrupteur") ||
           page_texte_egal(noeud->type, "sélection") ||
           page_texte_egal(noeud->type, "selection") ||
           page_texte_egal(noeud->type, "curseur") ||
           page_texte_egal(noeud->type, "lien");
}

/* ------------------------------------------------------------------
 * Mise à jour d’état et réactions
 * ------------------------------------------------------------------ */
static bool etat_differe(PageRuntime *rt)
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

static bool executer_expression(PageRuntime *rt, PageNoeud *noeud, Noeud *expression)
{
    Environnement *env;
    Valeur resultat = valeur_rien();
    bool ok;

    if (expression == NULL) {
        return false;
    }
    env = page_locaux_ouvrir(rt, noeud != NULL ? noeud->locaux : NULL);
    if (env == NULL) {
        page_runtime_signaler(rt, (Position){rt->fichier, 0, 0},
                              "Mémoire insuffisante pour exécuter une action.");
        return false;
    }
    erreur_reinitialiser();
    ok = interpreter_evaluer(expression, env, &resultat);
    valeur_liberer(&resultat);
    page_locaux_fermer(env);
    if (!ok) {
        page_runtime_signaler_courante(rt, "Action de page");
        return false;
    }
    return true;
}

bool page_runtime_action(PageNoeud *noeud, Noeud *expression)
{
    PageRuntime *rt;

    if (noeud == NULL || expression == NULL) {
        return false;
    }
    rt = noeud->runtime;
    if (rt->profondeur_evenement > 32) {
        page_runtime_signaler(rt, (Position){rt->fichier, 0, 0},
                              "Trop d’actions imbriquées : récursion probable.");
        return false;
    }
    rt->profondeur_evenement++;
    if (!executer_expression(rt, noeud, expression)) {
        rt->profondeur_evenement--;
        return false;
    }
    rt->profondeur_evenement--;
    etat_differe(rt);
    return true;
}

void page_noeud_dispatch(PageRuntime *rt, PageNoeud *noeud, const char *evenement)
{
    Noeud *expression;

    if (noeud == NULL || evenement == NULL || noeud->desactive) {
        return;
    }
    expression = page_noeud_expression_attribut(noeud, evenement);
    if (expression != NULL) {
        page_runtime_action(noeud, expression);
        return;
    }
    /* Le même clic est délivré en MOUSE_DOWN, MOUSE_UP puis CLIC : seul le
     * dernier doit soumettre, sinon chaque formulaire part deux fois. */
    if (page_texte_egal(evenement, "au_clic") && rt->soumission_en_cours) {
        return;
    }
    /* Pas de gestionnaire écrit à la main : un bouton déclaratif
     * (action + champs) soumet le formulaire. */
    if (page_texte_egal(evenement, "au_clic")) {
        }
    if (page_texte_egal(evenement, "au_clic") &&
        page_noeud_texte_attribut(noeud, "action") != NULL &&
        page_noeud_texte_attribut(noeud, "champs") != NULL) {
        rt->soumission_en_cours = true;
        page_runtime_soumettre(rt, noeud);
        rt->soumission_en_cours = false;
    }
}

/* ------------------------------------------------------------------
 * Soumission déclarative (.lui / .page)
 * ------------------------------------------------------------------ */
static char *valeur_du_champ(PageNoeud *noeud)
{
    const char *lie = page_noeud_texte_attribut(noeud, "lié");

    if (noeud->valeur_saisie != NULL) {
        return page_dupliquer(noeud->valeur_saisie);
    }

    if (lie == NULL) {
        lie = page_noeud_texte_attribut(noeud, "lie");
    }
    if (lie != NULL) {
        Valeur v = valeur_rien();

        if (interpreter_portee_lire(noeud->runtime->env, lie, &v)) {
            char *texte = page_valeur_vers_affichage(&v);

            valeur_liberer(&v);
            return texte;
        }
    }
    {
        const Valeur *v = page_noeud_attribut(noeud, "valeur");

        if (v != NULL) {
            return page_valeur_vers_affichage(v);
        }
    }
    if (page_noeud_est_editable(noeud)) {
        return page_dupliquer("");
    }
    return noeud->texte != NULL ? page_dupliquer(noeud->texte)
                                : page_dupliquer("");
}

static PageNoeud *trouver_champ(PageNoeud *noeud, const char *nom)
{
    if (noeud == NULL) {
        return NULL;
    }
    {
        const char *identite = page_noeud_texte_attribut(noeud, "nom");

        if (identite != NULL && page_texte_egal(identite, nom)) {
            return noeud;
        }
    }
    for (size_t i = 0; i < noeud->nombre_enfants; i++) {
        PageNoeud *trouve = trouver_champ(noeud->enfants[i], nom);

        if (trouve != NULL) {
            return trouve;
        }
    }
    return NULL;
}

static bool caractere_sur(const char *c)
{
    unsigned char u = (unsigned char)*c;

    return (u >= 'A' && u <= 'Z') || (u >= 'a' && u <= 'z') ||
           (u >= '0' && u <= '9') || u == '-' || u == '_' || u == '.' ||
           u == '~';
}

/* application/x-www-form-urlencoded : seuls les octets « sans risque »
 * passent tels quels, l’espace devient « + ». */
static void ajouter_echappe(PageTampon *t, const char *texte)
{
    static const char HEX[] = "0123456789ABCDEF";

    for (const unsigned char *p = (const unsigned char *)texte; *p != 0; p++) {
        if (*p == ' ') {
            page_tampon_ajouter_c(t, '+');
        } else if (caractere_sur((const char *)p)) {
            page_tampon_ajouter_c(t, (char)*p);
        } else {
            char e[3];

            e[0] = '%';
            e[1] = HEX[*p >> 4];
            e[2] = HEX[*p & 0x0F];
            page_tampon_ajouter(t, e, 3);
        }
    }
}

/* Découpe « a,b , c » et ajoute « nom=valeur » pour chaque champ connu. */
static void ajouter_champs(PageRuntime *rt, PageTampon *t, const char *liste)
{
    const char *p = liste;
    bool premier = true;

    while (*p != 0) {
        const char *debut;
        size_t longueur;

        while (*p == ' ' || *p == ',') {
            p++;
        }
        debut = p;
        while (*p != 0 && *p != ',') {
            p++;
        }
        longueur = (size_t)(p - debut);
        while (longueur > 0 && (debut[longueur - 1] == ' ' ||
                                debut[longueur - 1] == '\t')) {
            longueur--;
        }
        if (longueur == 0) {
            continue;
        }
        {
            char *nom = page_dupliquer_n(debut, longueur);
            PageNoeud *champ = nom != NULL ? trouver_champ(rt->racine, nom)
                                           : NULL;

            if (champ != NULL) {
                char *valeur = valeur_du_champ(champ);

                if (!premier) {
                    page_tampon_ajouter_c(t, '&');
                }
                ajouter_echappe(t, nom);
                page_tampon_ajouter_c(t, '=');
                ajouter_echappe(t, valeur != NULL ? valeur : "");
                premier = false;
                free(valeur);
            }
            free(nom);
        }
    }
}

static bool page_recue(const char *corps)
{
    const char *p = corps;

    while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') {
        p++;
    }
    return page_format_detecter(p) != PAGE_FORMAT_LUCP ||
           page_texte_egal(p, "") ;
}

/* Le corps d’une réponse peut être directement un document de page, ou un
 * objet JSON qui porte le document dans son champ « corps » (service qui
 * répond du JSON même pour une page). Renvoie une copie du document, ou NULL. */
static char *document_de_reponse(const char *corps)
{
    char *erreur = NULL;
    Valeur analyse;
    char *resultat = NULL;

    if (corps == NULL) {
        return NULL;
    }
    if (page_recue(corps)) {
        return page_dupliquer(corps);
    }
    analyse = page_json_analyser(corps, strlen(corps), &erreur);
    if (erreur == NULL && analyse.type == V_DICTIONNAIRE) {
        Valeur *texte = dictionnaire_chercher(analyse.comme.objet, "corps");

        if (texte != NULL && texte->type == V_TEXTE &&
            texte->comme.texte.donnees != NULL &&
            page_recue(texte->comme.texte.donnees)) {
            resultat = page_dupliquer(texte->comme.texte.donnees);
        }
    }
    free(erreur);
    valeur_liberer(&analyse);
    return resultat;
}

bool page_runtime_soumettre(PageRuntime *rt, PageNoeud *bouton)
{
    const char *action = page_noeud_texte_attribut(bouton, "action");
    const char *methode = page_noeud_texte_attribut(bouton, "methode");
    const char *champs = page_noeud_texte_attribut(bouton, "champs");
    char *corps = NULL;
    char *reponse = NULL;

    if (rt == NULL || action == NULL || champs == NULL) {
        return false;
    }
    if (rt->hote.requete == NULL || !rt->hote.autoriser_reseau) {
        page_runtime_signaler(rt, bouton->modele != NULL
                                       ? bouton->modele->position
                                       : (Position){NULL, 0, 0},
                              "L’envoi de formulaire demande l’accès réseau, "
                              "que cet hôte n’autorise pas.");
        return false;
    }
    {
        PageTampon t;

        page_tampon_init(&t);
        ajouter_champs(rt, &t, champs);
        corps = t.donnees != NULL ? t.donnees : page_dupliquer("");
    }
    reponse = rt->hote.requete(rt->hote.contexte,
                               methode != NULL ? methode : "post", action, corps,
                               "Content-Type: application/x-www-form-urlencoded");
    free(corps);
    if (reponse == NULL) {
        page_runtime_signaler(rt, bouton->modele != NULL
                                       ? bouton->modele->position
                                       : (Position){NULL, 0, 0},
                              "Aucune réponse du service pour « %s ».", action);
        return false;
    }
    {
        char *erreur = NULL;
        Valeur analyse = page_json_analyser(reponse, strlen(reponse), &erreur);
        bool traite = false;

        if (erreur == NULL && analyse.type == V_DICTIONNAIRE) {
            Valeur *statut = dictionnaire_chercher(analyse.comme.objet, "statut");
            Valeur *texte = dictionnaire_chercher(analyse.comme.objet, "corps");

            if (texte != NULL && texte->type == V_TEXTE && texte->comme.texte.donnees != NULL) {
                char *doc = document_de_reponse(texte->comme.texte.donnees);

                if (doc != NULL) {
                    free(rt->source_differee);
                    free(rt->fichier_differe);
                    rt->source_differee = doc;
                    rt->fichier_differe = page_dupliquer(action);
                    traite = true;
                } else if (statut != NULL && statut->type == V_NOMBRE &&
                           statut->comme.nombre >= 400) {
                    page_runtime_signaler(rt, bouton->modele != NULL
                                                   ? bouton->modele->position
                                                   : (Position){NULL, 0, 0},
                                          "%s", doc);
                    traite = true;
                }
            }
        }
        free(erreur);
        valeur_liberer(&analyse);
        (void)traite;
    }
    free(reponse);
    return rt->source_differee != NULL;
}

bool page_runtime_charger_differee(PageRuntime *rt)
{
    char *source;
    char *fichier;

    if (rt == NULL || rt->source_differee == NULL) {
        return false;
    }
    source = rt->source_differee;
    fichier = rt->fichier_differe;
    rt->source_differee = NULL;
    rt->fichier_differe = NULL;
    page_runtime_charger_source(rt, source, fichier != NULL ? fichier : "réponse");
    free(source);
    free(fichier);
    return true;
}

/* ------------------------------------------------------------------
 * Style après changement d’état d’interaction
 * ------------------------------------------------------------------ */
static void rafraichir_styles(PageRuntime *rt)
{
    if (rt->racine != NULL) {
        page_arbre_calculer_styles(rt->racine, rt, NULL);
    }
    rt->disposition_sale = true;
    rt->dessin_sale = true;
}

/* ------------------------------------------------------------------
 * Survol
 * ------------------------------------------------------------------ */
static bool est_ancetre(PageNoeud *ancetre, PageNoeud *noeud)
{
    for (PageNoeud *p = noeud; p != NULL; p = p->parent) {
        if (p == ancetre) {
            return true;
        }
    }
    return false;
}

static void changer_survol(PageRuntime *rt, PageNoeud *nouveau, double x, double y)
{
    PageNoeud *ancien = rt->survol;
    bool change = false;

    (void)x;
    (void)y;
    if (ancien == nouveau) {
        return;
    }
    if (ancien != NULL && !est_ancetre(ancien, nouveau)) {
        ancien->survol = false;
        page_noeud_dispatch(rt, ancien, "au_sortie");
        change = true;
    }
    if (nouveau != NULL) {
        if (!nouveau->survol) {
            nouveau->survol = true;
            change = true;
        }
        if (!est_ancetre(nouveau, ancien)) {
            page_noeud_dispatch(rt, nouveau, "au_survol");
        }
    }
    rt->survol = nouveau;
    if (change) {
        rafraichir_styles(rt);
    }
}

/* ------------------------------------------------------------------
 * Focus
 * ------------------------------------------------------------------ */
static void collecter_focus(PageNoeud *noeud, PageNoeud ***liste, size_t *nombre,
                            size_t *capacite)
{
    if (noeud == NULL) {
        return;
    }
    if (est_focusable(noeud)) {
        if (*nombre == *capacite) {
            size_t c = *capacite == 0 ? 32 : *capacite * 2;
            PageNoeud **nouveaux = realloc(*liste, c * sizeof *nouveaux);

            if (nouveaux == NULL) {
                return;
            }
            *liste = nouveaux;
            *capacite = c;
        }
        (*liste)[(*nombre)++] = noeud;
    }
    for (size_t i = 0; i < noeud->nombre_enfants; i++) {
        collecter_focus(noeud->enfants[i], liste, nombre, capacite);
    }
}

static void changer_focus(PageRuntime *rt, PageNoeud *nouveau)
{
    PageNoeud *ancien = rt->focus;

    if (ancien == nouveau) {
        return;
    }
    if (ancien != NULL) {
        ancien->focus = false;
        page_noeud_dispatch(rt, ancien, "au_blur");
    }
    rt->focus = nouveau;
    if (nouveau != NULL) {
        nouveau->focus = true;
        rt->cle_focus = nouveau->cle;
        page_noeud_dispatch(rt, nouveau, "au_focus");
    } else {
        rt->cle_focus = 0;
    }
    rafraichir_styles(rt);
}

static void focus_suivant(PageRuntime *rt, bool arriere)
{
    PageNoeud **liste = NULL;
    size_t n = 0;
    size_t capacite = 0;
    long index = -1;

    collecter_focus(rt->racine, &liste, &n, &capacite);
    for (size_t i = 0; i < n; i++) {
        if (liste[i] == rt->focus) {
            index = (long)i;
            break;
        }
    }
    if (n > 0) {
        long suivant;

        if (index < 0) {
            suivant = arriere ? (long)n - 1 : 0;
        } else {
            suivant = index + (arriere ? -1 : 1);
            if (suivant < 0) suivant = (long)n - 1;
            if (suivant >= (long)n) suivant = 0;
        }
        changer_focus(rt, liste[suivant]);
    }
    free(liste);
}

/* ------------------------------------------------------------------
 * Édition de texte
 * ------------------------------------------------------------------ */
static size_t octets_avant_curseur(const char *texte, size_t curseur)
{
    return utf8_octets(texte, curseur);
}

static void definir_valeur_editable(PageRuntime *rt, PageNoeud *noeud,
                                    const char *texte)
{
    const char *lie = nom_lie(noeud);

    if (lie != NULL) {
        Valeur v = valeur_texte_copie(texte);

        if (!page_etats_appliquer(rt, lie, v)) {
            return;
        }
        etat_differe(rt);
    } else {
        page_noeud_definir_saisie(noeud, texte);
        rt->disposition_sale = true;
        rt->dessin_sale = true;
    }
    rt->arbre_sale = true;
    rt->dessin_sale = true;
}

void page_runtime_ecrire_texte_edite(PageRuntime *rt, PageNoeud *noeud,
                                     const char *texte)
{
    char *actuel;
    size_t longueur;
    size_t octets;
    PageTampon t;

    if (!page_noeud_est_editable(noeud) || texte == NULL) {
        return;
    }
    actuel = valeur_editable(noeud);
    longueur = utf8_longueur(actuel);
    if (noeud->curseur > longueur) {
        noeud->curseur = longueur;
    }
    octets = octets_avant_curseur(actuel, noeud->curseur);
    page_tampon_init(&t);
    page_tampon_ajouter(&t, actuel, octets);
    page_tampon_ajouter_texte(&t, texte);
    page_tampon_ajouter_texte(&t, actuel + octets);
    definir_valeur_editable(rt, noeud, t.donnees != NULL ? t.donnees : "");
    noeud->curseur += utf8_longueur(texte);
    noeud->ancre = noeud->curseur;
    page_tampon_liberer(&t);
    free(actuel);
}

static void supprimer_avant(PageRuntime *rt, PageNoeud *noeud)
{
    char *actuel = valeur_editable(noeud);
    size_t longueur = utf8_longueur(actuel);
    PageTampon t;

    if (noeud->curseur == 0 || longueur == 0) {
        free(actuel);
        return;
    }
    page_tampon_init(&t);
    page_tampon_ajouter(&t, actuel, octets_avant_curseur(actuel, noeud->curseur - 1));
    page_tampon_ajouter_texte(&t,
                              actuel + octets_avant_curseur(actuel, noeud->curseur));
    definir_valeur_editable(rt, noeud, t.donnees != NULL ? t.donnees : "");
    if (noeud->curseur > 0) {
        noeud->curseur--;
    }
    noeud->ancre = noeud->curseur;
    page_tampon_liberer(&t);
    free(actuel);
}

static void supprimer_apres(PageRuntime *rt, PageNoeud *noeud)
{
    char *actuel = valeur_editable(noeud);
    size_t longueur = utf8_longueur(actuel);
    PageTampon t;

    if (noeud->curseur >= longueur) {
        free(actuel);
        return;
    }
    page_tampon_init(&t);
    page_tampon_ajouter(&t, actuel, octets_avant_curseur(actuel, noeud->curseur));
    page_tampon_ajouter_texte(&t,
                              actuel + octets_avant_curseur(actuel, noeud->curseur + 1));
    definir_valeur_editable(rt, noeud, t.donnees != NULL ? t.donnees : "");
    noeud->ancre = noeud->curseur;
    page_tampon_liberer(&t);
    free(actuel);
}

/* ------------------------------------------------------------------
 * Composants interactifs sans gestionnaire explicite
 * ------------------------------------------------------------------ */
static void basculer_valeur(PageNoeud *noeud)
{
    PageRuntime *rt;

    if (noeud == NULL) {
        return;
    }
    rt = noeud->runtime;
    const char *lie = nom_lie(noeud);
    const char *type = noeud->type;

    if (lie == NULL) {
        return;
    }
    if (page_texte_egal(type, "case") || page_texte_egal(type, "interrupteur")) {
        Valeur actuelle = valeur_rien();
        bool nouveau = true;

        if (interpreter_portee_lire(rt->env, lie, &actuelle)) {
            nouveau = !page_valeur_est_vraie(&actuelle);
            valeur_liberer(&actuelle);
        }
        page_etats_appliquer(rt, lie, valeur_booleen(nouveau));
    } else if (page_texte_egal(type, "radio")) {
        const Valeur *valeur = page_noeud_attribut(noeud, "valeur");

        if (valeur != NULL) {
            page_etats_appliquer(rt, lie, valeur_copier(*valeur));
        } else {
            page_etats_appliquer(rt, lie, valeur_texte_copie(
                noeud->texte != NULL ? noeud->texte : ""));
        }
    }
    noeud->selectionne = !noeud->selectionne;
    page_etats_recalculer_derives(rt);
    etat_differe(rt);
}

/* ------------------------------------------------------------------
 * Défilement
 * ------------------------------------------------------------------ */
static PageNoeud *conteneur_defilant(PageNoeud *noeud)
{
    for (PageNoeud *p = noeud; p != NULL; p = p->parent) {
        if (page_texte_egal(p->type, "défilement") ||
            page_texte_egal(p->type, "defilement") ||
            page_texte_egal(p->type, "liste") ||
            page_texte_egal(p->type, "tableau") ||
            p->style.couper_texte) {
            return p;
        }
    }
    return NULL;
}

static void defiler(PageRuntime *rt, PageNoeud *noeud, double dx, double dy)
{
    PageNoeud *c = conteneur_defilant(noeud);
    double maximum;

    if (c == NULL) {
        return;
    }
    maximum = c->hauteur_contenu - c->ch;
    if (maximum < 0) {
        maximum = 0;
    }
    c->defile_y += dy;
    c->defile_x += dx;
    if (c->defile_y > maximum) c->defile_y = maximum;
    if (c->defile_y < 0) c->defile_y = 0;
    if (c->defile_x < 0) c->defile_x = 0;
    page_noeud_dispatch(rt, c, "au_défilement");
    if (page_noeud_expression_attribut(c, "au_défilement") == NULL) {
        page_noeud_dispatch(rt, c, "au_defilement");
    }
    rt->disposition_sale = true;
    rt->dessin_sale = true;
}

/* ------------------------------------------------------------------
 * Touches
 * ------------------------------------------------------------------ */
static void touche_edition(PageRuntime *rt, PageNoeud *focus, uint32_t touche)
{
    char *texte;
    size_t longueur;
    (void)rt;

    texte = valeur_editable(focus);
    longueur = utf8_longueur(texte);
    switch (touche) {
    case TOUCHE_RETOUR:
        supprimer_avant(rt, focus);
        break;
    case TOUCHE_SUPPR:
        supprimer_apres(rt, focus);
        break;
    case TOUCHE_GAUCHE:
        if (focus->curseur > 0) focus->curseur--;
        focus->ancre = focus->curseur;
        break;
    case TOUCHE_DROITE:
        if (focus->curseur < longueur) focus->curseur++;
        focus->ancre = focus->curseur;
        break;
    case TOUCHE_DEBUT:
        focus->curseur = 0;
        focus->ancre = 0;
        break;
    case TOUCHE_FIN:
        focus->curseur = longueur;
        focus->ancre = longueur;
        break;
    case TOUCHE_ENTREE:
        if (page_texte_egal(focus->type, "zone_texte")) {
            page_runtime_ecrire_texte_edite(rt, focus, "\n");
        } else {
            page_noeud_dispatch(rt, focus, "au_soumission");
        }
        break;
    default:
        break;
    }
    free(texte);
    rt->dessin_sale = true;
}

static void touche_non_edition(PageRuntime *rt, uint32_t touche, int mods)
{
    if (touche == TOUCHE_TABULATION) {
        focus_suivant(rt, (mods & 1) != 0);
        return;
    }
    if (rt->focus == NULL) {
        return;
    }
    if (touche == TOUCHE_ENTREE) {
        page_noeud_dispatch(rt, rt->focus, "au_clic");
        basculer_valeur(rt->focus);
    }
}

/* ------------------------------------------------------------------
 * Événement principal
 * ------------------------------------------------------------------ */
bool page_runtime_evenement(PageRuntime *rt, const PageEvenement *evenement)
{
    PageNoeud *cible;

    if (rt == NULL || evenement == NULL || rt->racine == NULL) {
        return false;
    }
    if (evenement->type == PAGE_EV_REDIMENSION) {
        page_runtime_definir_taille(rt, evenement->largeur_fenetre,
                                    evenement->hauteur_fenetre);
        /* rien n’a été parcouru : on peut charger une page en attente */
        page_runtime_charger_differee(rt);
        return true;
    }

    cible = page_arbre_hit_test(rt->racine, evenement->x, evenement->y);

    switch (evenement->type) {
    case PAGE_EV_MOUSE_MOVE:
        changer_survol(rt, cible, evenement->x, evenement->y);
        break;
    case PAGE_EV_MOUSE_DOWN:
        rt->presse = cible;
        if (cible != NULL) {
            cible->actif = true;
            if (page_noeud_est_editable(cible)) {
                changer_focus(rt, cible);
            }
        }
        break;
    case PAGE_EV_MOUSE_UP:
        if (cible != NULL) {
            cible->actif = false;
            if (rt->presse == cible) {
                if (page_noeud_est_editable(cible)) {
                    changer_focus(rt, cible);
                }
                page_noeud_dispatch(rt, cible, "au_clic");
                basculer_valeur(cible);
                /* un hôte qui envoie UP puis CLIC ne doit pas agir deux fois */
                rt->clic_traite = cible->cle;
            }
        }
        rt->presse = NULL;
        break;
    case PAGE_EV_CLIC:
        if (cible != NULL && rt->clic_traite != cible->cle) {
            page_noeud_dispatch(rt, cible, "au_clic");
            basculer_valeur(cible);
        }
        rt->clic_traite = 0;
        break;
    case PAGE_EV_DOUBLE_CLIC:
        if (cible != NULL) {
            page_noeud_dispatch(rt, cible, "au_double_clic");
        }
        break;
    case PAGE_EV_MOELLETTE:
        if (cible != NULL) {
            defiler(rt, cible, evenement->delta_x, evenement->delta_y);
        }
        break;
    case PAGE_EV_TEXTE:
        if (rt->focus != NULL && evenement->texte != NULL) {
            page_runtime_ecrire_texte_edite(rt, rt->focus, evenement->texte);
        }
        break;
    case PAGE_EV_TOUCHE:
        if (rt->focus != NULL && page_noeud_est_editable(rt->focus)) {
            touche_edition(rt, rt->focus, evenement->touche);
        } else {
            touche_non_edition(rt, evenement->touche, evenement->touches);
        }
        break;
    case PAGE_EV_FOCUS:
    case PAGE_EV_BLUR:
    case PAGE_EV_SURVOL:
    case PAGE_EV_SORTIE:
    case PAGE_EV_DEFILEMENT:
    case PAGE_EV_REDIMENSION:
        break;
    }

    if (rt->arbre_sale) {
        page_runtime_construire(rt);
    }
    /* Une soumission a pu mettre une page en attente : on la charge
     * maintenant, une fois l’arbre courant totalement déréférencé. */
    if (page_runtime_charger_differee(rt)) {
        rt->arbre_sale = false;
    }
    return true;
}

/* ------------------------------------------------------------------
 * Test de survol
 * ------------------------------------------------------------------ */
static bool point_dans_rect(double x, double y, double rx, double ry, double l,
                            double h)
{
    return x >= rx && x < rx + l && y >= ry && y < ry + h;
}

PageNoeud *page_arbre_hit_test(PageNoeud *racine, double x, double y)
{
    if (racine == NULL || !racine->style.visible) {
        return NULL;
    }
    if (!point_dans_rect(x, y, racine->x, racine->y, racine->largeur,
                         racine->hauteur)) {
        return NULL;
    }
    for (size_t i = racine->nombre_enfants; i > 0; i--) {
        PageNoeud *enfant = racine->enfants[i - 1];

        if (point_dans_rect(x, y, enfant->x, enfant->y, enfant->largeur,
                            enfant->hauteur)) {
            PageNoeud *dedans = page_arbre_hit_test(enfant, x, y);

            if (dedans != NULL) {
                /* respecter le découpage des conteneurs défilants */
                bool cache = false;

                for (PageNoeud *p = dedans->parent; p != NULL; p = p->parent) {
                    if (page_texte_egal(p->type, "défilement") ||
                        page_texte_egal(p->type, "defilement") ||
                        page_texte_egal(p->type, "liste") ||
                        p->style.couper_texte) {
                        if (!point_dans_rect(x, y, p->cx, p->cy, p->cw, p->ch)) {
                            cache = true;
                            break;
                        }
                    }
                }
                if (!cache) {
                    return dedans;
                }
            }
        }
    }
    return racine;
}
