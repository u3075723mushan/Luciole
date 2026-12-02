/* ============================================================
 * test_formats.c —— formats .lui et .page
 *
 * Vérifie que le moteur charge les trois écritures de la même page
 * (.lucp, .lui, .page) et que la détection de format ne confond
 * jamais un document .lucp avec une page simplifiée.
 * ============================================================ */

#include "page_disposition.h"
#include "page_formats.h"
#include "page_runtime_interne.h"
#include "page_runtime.h"
#include "page_util.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int echecs = 0;

static bool a_attribut(const PageModele *noeud, const char *nom)
{
    for (size_t i = 0; i < noeud->nombre_attributs; i++) {
        if (page_texte_egal(noeud->attributs[i].nom, nom)) {
            return true;
        }
    }
    return false;
}

static void ok(const char *nom)
{
    printf("  ok   %s\n", nom);
}

static void echec(const char *nom, const char *detail)
{
    fprintf(stderr, "  ÉCHEC %s : %s\n", nom, detail != NULL ? detail : "");
    echecs++;
}

/* ------------------------------------------------------------------ */
static void tester_detection(void)
{
    static const struct {
        const char *source;
        PageFormat format;
        const char *nom;
    } CAS[] = {
        {"PAGE|fond=#0b1020|Connexion\nCOL|marge=28\nFINPAGE\n",
         PAGE_FORMAT_LUI, "détection .lui"},
        {"page \"Connexion\"\n  colonne marge 28\n    titre \"Bonjour\"\n  fin\n",
         PAGE_FORMAT_PAGE, "détection .page"},
        {"page \"Test\" thème \"sombre\"\n  colonne\n  fin\nfin\n",
         PAGE_FORMAT_LUCP, "détection .lucp (thème)"},
        {"page \"Test\"\n  état compte = \"\"\n  colonne\n  fin\nfin\n",
         PAGE_FORMAT_LUCP, "détection .lucp (état)"},
        {"\xEF\xBB\xBFpage \"Test\"\n  colonne\n  fin\n",
         PAGE_FORMAT_PAGE, "détection avec BOM"},
        {"  \n\npage \"Test\"\n  colonne\n  fin\n",
         PAGE_FORMAT_PAGE, "détection après lignes vides"},
        {"soit x = 1\n", PAGE_FORMAT_LUCP, "détection programme .luc"}
    };

    for (size_t i = 0; i < sizeof CAS / sizeof CAS[0]; i++) {
        PageFormat trouve = page_format_detecter(CAS[i].source);

        if (trouve != CAS[i].format) {
            echec(CAS[i].nom, "format inattendu");
        } else {
            ok(CAS[i].nom);
        }
    }
}

/* ------------------------------------------------------------------ */
static void tester_lui(void)
{
    static const char SOURCE[] =
        "PAGE|fond=#0b1020|Connexion\n"
        "COL|marge=28,espace=14\n"
        "TITRE|taille=30,gras=1|Bonjour\n"
        "CHAMP|nom=compte,secret=1|Mot de passe\n"
        "BTN|action=/connexion,methode=post|Entrer\n"
        "TAB||Site\x1f" "Mer\n"
        "RANGEE||A\x1f" "Est\n"
        "RANGEE||B\x1f" "Ouest\n"
        "FIN\n"
        "VIDE||10\n"
        "FILET|\n"
        "FIN\n"
        "FINPAGE\n";
    PageDocument *doc = page_lui_analyser(SOURCE, "test.lui");

    if (doc == NULL) {
        echec("analyse .lui", erreur_message_courant());
        return;
    }
    if (doc->titre == NULL || strcmp(doc->titre, "Connexion") != 0) {
        echec("titre .lui", doc->titre != NULL ? doc->titre : "(aucun)");
    } else {
        ok("titre .lui");
    }
    if (doc->nombre_racine != 1 || doc->racine[0]->nombre_enfants != 1) {
        echec("arbre .lui", "nombre de nœuds inattendu");
    } else {
        PageModele *colonne = doc->racine[0]->enfants[0];
        PageModele *champ = colonne->enfants[1];
        PageModele *bouton = colonne->enfants[2];
        PageModele *tableau = colonne->enfants[3];

        if (!page_texte_egal(colonne->type, "colonne") || colonne->nombre_enfants != 6) {
            echec("conteneur .lui", colonne->type);
        } else if (!page_texte_egal(champ->type, "champ_secret")) {
            echec("champ secret .lui", champ->type);
        } else if (!a_attribut(bouton, "au_clic")) {
            echec("bouton .lui", "attribut au_clic manquant");
        } else if (!page_texte_egal(tableau->type, "tableau")) {
            echec("tableau .lui", tableau->type);
        } else {
            ok("arbre .lui (colonne, champ secret, tableau)");
        }
    }
    page_document_liberer(doc);
}

static void tester_lui_invalide(void)
{
    static const struct {
        const char *source;
        const char *nom;
    } CAS[] = {
        {"COL|marge=1\nFIN\n", "refus .lui sans PAGE"},
        {"PAGE|t=x|T\nCOL|\n", "refus .lui sans FIN"},
        {"PAGE|t=x|T\nZZZ|\nFINPAGE\n", "refus code inconnu"},
        {"PAGE|t=x|T\nFIN\nFINPAGE\n", "refus FIN orphelin"}
    };

    for (size_t i = 0; i < sizeof CAS / sizeof CAS[0]; i++) {
        PageDocument *doc = page_lui_analyser(CAS[i].source, "casse.lui");

        if (doc != NULL) {
            echec(CAS[i].nom, "document accepté à tort");
            page_document_liberer(doc);
        } else if (erreur_position_courante().ligne <= 0) {
            echec(CAS[i].nom, "position d’erreur absente");
        } else {
            ok(CAS[i].nom);
        }
    }
}

/* ------------------------------------------------------------------ */
static void tester_page(void)
{
    static const char SOURCE[] =
        "# page de test\n"
        "page \"Connexion\" fond \"#0b1020\"\n"
        "  colonne marge 28 espace 14\n"
        "    titre \"Bonjour\" taille 30 gras\n"
        "    vide 10\n"
        "    filet\n"
        "    carte \"Compte\"\n"
        "      champ \"账号\" nom compte placeholder \"请输入账号\"\n"
        "      champ \"口令\" nom mot_de_passe secret\n"
        "      bouton \"进入\" action /connexion methode post\n"
        "    fin\n"
        "    tableau \"站点\" \"海域\"\n"
        "      rangee \"A\" \"东海\"\n"
        "      rangee \"B\" \"南海\"\n"
        "    fin\n"
        "  fin\n";
    PageDocument *doc = page_page_analyser(SOURCE, "test.page");

    if (doc == NULL) {
        echec("analyse .page", erreur_message_courant());
        return;
    }
    if (doc->titre == NULL || strcmp(doc->titre, "Connexion") != 0) {
        echec("titre .page", doc->titre != NULL ? doc->titre : "(aucun)");
    } else if (doc->nombre_racine != 1) {
        echec("racine .page", "racine unique attendue");
    } else {
        PageModele *colonne = doc->racine[0]->enfants[0];

        if (!page_texte_egal(colonne->type, "colonne") ||
            colonne->nombre_enfants != 5) {
            echec("colonne .page", colonne->type);
        } else {
            PageModele *titre = colonne->enfants[0];
            PageModele *filet = colonne->enfants[2];
            PageModele *carte = colonne->enfants[3];
            PageModele *champ = carte->enfants[2];

            if (!page_texte_egal(titre->type, "titre") || titre->contenu == NULL ||
                strcmp(titre->contenu->texte, "Bonjour") != 0) {
                echec("titre .page", "contenu inattendu");
            } else if (!page_texte_egal(filet->type, "séparateur")) {
                echec("filet .page", filet->type);
            } else if (!page_texte_egal(carte->enfants[0]->type, "titre") ||
                       strcmp(carte->enfants[0]->contenu->texte, "Compte") != 0) {
                echec("carte .page", "titre de carte manquant");
            } else if (!page_texte_egal(champ->type, "champ_secret")) {
                echec("champ secret .page", champ->type);
            } else {
                ok("arbre .page (titre, filet, carte, champ secret)");
            }
        }
    }
    page_document_liberer(doc);
}

static void tester_page_options(void)
{
    PageDocument *doc = page_page_analyser(
        "page \"T\"\n"
        "  titre \"x\" taille 12px couleur #0b1020\n"
        "  bouton \"y\" action /route methode post ton primaire\n"
        "  texte \"z\" gras\n",
        "options.page");

    if (doc == NULL) {
        echec("options .page", erreur_message_courant());
        return;
    }
    {
        PageModele *titre = doc->racine[0]->enfants[0];
        PageModele *bouton = doc->racine[0]->enfants[1];
        PageModele *texte = doc->racine[0]->enfants[2];
        bool ok_taille = false;
        bool ok_couleur = false;
        bool ok_action = false;
        bool ok_gras = false;

        for (size_t i = 0; i < titre->nombre_attributs; i++) {
            if (page_texte_egal(titre->attributs[i].nom, "taille")) {
                ok_taille = true;
            }
            if (page_texte_egal(titre->attributs[i].nom, "couleur") &&
                page_texte_egal(titre->attributs[i].valeurs[0].texte, "#0b1020")) {
                ok_couleur = true;
            }
        }
        for (size_t i = 0; i < bouton->nombre_attributs; i++) {
            if (page_texte_egal(bouton->attributs[i].nom, "au_clic")) {
                ok_action = true;
            }
        }
        for (size_t i = 0; i < texte->nombre_attributs; i++) {
            if (page_texte_egal(texte->attributs[i].nom, "gras")) {
                ok_gras = true;
            }
        }
        if (!ok_taille || !ok_couleur) {
            echec("options .page", "taille ou couleur absente");
        } else if (!ok_action) {
            echec("action .page", "gestionnaire au_clic absent");
        } else if (!ok_gras) {
            echec("drapeau .page", "gras absent");
        } else {
            ok("options .page (unité, couleur nue, action, drapeau)");
        }
    }
    page_document_liberer(doc);
}

static void tester_page_invalide(void)
{
    static const struct {
        const char *source;
        const char *nom;
        const char *attendu;
    } CAS[] = {
        {"titre \"x\"\n", "refus .page sans page", "commence par"},
        {"page \"T\"\n  colonne\n    titre \"x\"\n", "refus .page sans fin", "fin"},
        {"page \"T\"\n  titre \"x\n", "refus .page chaîne ouverte", "Chaîne"},
        {"page \"T\"\n  titre \"x\" nom titre\n", "refus mot réservé", "Valeur"},
        {"page \"T\"\n  inconnu \"x\"\n", "refus instruction inconnue", "inconnue"}
    };

    for (size_t i = 0; i < sizeof CAS / sizeof CAS[0]; i++) {
        PageDocument *doc = page_page_analyser(CAS[i].source, "casse.page");

        if (doc != NULL) {
            echec(CAS[i].nom, "page acceptée à tort");
            page_document_liberer(doc);
        } else if (erreur_position_courante().ligne <= 0) {
            echec(CAS[i].nom, "position d’erreur absente");
        } else if (strstr(erreur_message_courant(), CAS[i].attendu) == NULL) {
            echec(CAS[i].nom, erreur_message_courant());
        } else {
            ok(CAS[i].nom);
        }
    }
}

/* ------------------------------------------------------------------ */
static void tester_chargement(void)
{
    PageHote hote;
    PageRuntime *rt;
    static const char *LUI =
        "PAGE|fond=#0b1020|Connexion\n"
        "COL|\n"
        "TITRE||Bonjour\n"
        "BTN|action=/suite|Suivant\n"
        "FIN\n"
        "FINPAGE\n";

    memset(&hote, 0, sizeof hote);
    hote.autoriser_fichiers = true;
    rt = page_runtime_creer(&hote);
    if (!page_runtime_charger_source(rt, LUI, "test.lui")) {
        echec("chargement .lui", page_runtime_message_erreur(rt));
    } else if (page_runtime_document(rt) == NULL ||
               page_runtime_document(rt)->nombre_racine != 1) {
        echec("chargement .lui", "arbre vide");
    } else {
        page_runtime_definir_taille(rt, 800, 600);
        page_runtime_construire(rt);
        if (page_runtime_racine(rt) == NULL ||
            page_runtime_racine(rt)->nombre_enfants == 0) {
            echec("construction .lui", "aucun nœud construit");
        } else {
            ok("chargement et construction .lui");
        }
    }
    page_runtime_liberer(rt);
}

static void tester_lucp_intact(void)
{
    static const char *SOURCE =
        "page \"Test\" thème \"sombre\"\n"
        "  thème \"sombre\"\n"
        "    fond \"#0b1020\"\n"
        "  fin\n"
        "  état compte = \"\"\n"
        "  colonne\n"
        "    titre \"Bonjour\"\n"
        "  fin\n"
        "fin\n";
    PageDocument *doc = page_analyser_auto(SOURCE, "test.lucp");

    if (doc == NULL) {
        echec("chargement .lucp", erreur_message_courant());
        return;
    }
    if (doc->nombre_etats != 1 || doc->nombre_themes != 1) {
        echec("chargement .lucp", "états ou thèmes perdus");
    } else {
        ok("chargement .lucp intact");
    }
    page_document_liberer(doc);
}

/* Les marges par côté et l’interligne font partie des options de page : le
 * moteur doit les recevoir et en tenir compte dans la mise en page. */
static void tester_options_typographiques(void)
{
    static const char *SOURCE =
        "page \"Aéré\"\n"
        "  colonne marge_haut 8 marge_bas 24 marge_gauche 32 marge_droite 32\n"
        "    titre \"Titre\" marge_bas 6\n"
        "    texte \"Un paragraphe.\" interligne 2.2 enrouler italique\n"
        "  fin\n";
    PageDocument *doc = page_page_analyser(SOURCE, "typographie.page");

    if (doc == NULL) {
        echec("options typographiques", erreur_message_courant());
        return;
    }
    {
        PageModele *colonne = doc->racine[0]->enfants[0];
        PageModele *titre = colonne->enfants[0];
        PageModele *texte = colonne->enfants[1];

        if (!a_attribut(colonne, "marge_haut") || !a_attribut(colonne, "marge_bas") ||
            !a_attribut(colonne, "marge_gauche") || !a_attribut(colonne, "marge_droite")) {
            echec("marges par côté .page", "option absente");
        } else if (!a_attribut(titre, "marge_bas")) {
            echec("marge basse .page", "option absente");
        } else if (!a_attribut(texte, "interligne") || !a_attribut(texte, "enrouler") ||
                   !a_attribut(texte, "italique")) {
            echec("interligne et drapeaux .page", "option absente");
        } else {
            ok("options typographiques .page (marges, interligne, drapeaux)");
        }
    }
    page_document_liberer(doc);
}

static PageNoeud *premier_noeud_de_type(PageNoeud *racine, const char *type)
{
    if (racine == NULL) {
        return NULL;
    }
    if (page_texte_egal(racine->type, type)) {
        return racine;
    }
    for (size_t i = 0; i < racine->nombre_enfants; i++) {
        PageNoeud *trouve = premier_noeud_de_type(racine->enfants[i], type);

        if (trouve != NULL) {
            return trouve;
        }
    }
    return NULL;
}

static double hauteur_premier_texte(const char *source, const char *nom)
{
    PageHote hote;
    PageRuntime *rt;
    double hauteur = -1;

    memset(&hote, 0, sizeof hote);
    hote.autoriser_fichiers = true;
    rt = page_runtime_creer(&hote);
    if (rt == NULL) {
        return -1;
    }
    if (page_runtime_charger_source(rt, source, nom)) {
        page_runtime_definir_taille(rt, 800, 600);
        page_runtime_construire(rt);
        page_disposer_arbre(rt, NULL);
        {
            PageNoeud *texte = premier_noeud_de_type(page_runtime_racine(rt),
                                                     "texte");

            if (texte != NULL) {
                hauteur = texte->hauteur;
            }
        }
    }
    page_runtime_liberer(rt);
    return hauteur;
}

static void tester_interligne_mise_en_page(void)
{
    static const char *NORMAL =
        "PAGE|T\nCOL|\nTEXTE|taille=14|une ligne\nTEXTE|taille=14|deux\nFIN\nFINPAGE\n";
    static const char *AERE =
        "PAGE|T\nCOL|\nTEXTE|taille=14,interligne=2.2|une ligne\n"
        "TEXTE|taille=14|deux\nFIN\nFINPAGE\n";
    double normal = hauteur_premier_texte(NORMAL, "normal.lui");
    double aere = hauteur_premier_texte(AERE, "aere.lui");

    if (normal <= 0 || aere <= 0) {
        echec("interligne en mise en page", "hauteur non mesurée");
    } else if (aere <= normal * 1.4) {
        echec("interligne en mise en page", "la ligne ne s’allonge pas");
    } else {
        ok("interligne en mise en page (ligne allongée)");
    }
}

/* Un .lui est le rendu d’une .page : les deux doivent produire exactement
 * le même arbre. On compare une empreinte textuelle (type, texte, boîte). */
static void empiler_arbre(PageNoeud *noeud, PageTampon *t, int profondeur)
{
    if (noeud == NULL) {
        return;
    }
    page_tampon_ajouter_f(t, "%*s%s|%s|%.1f,%.1f,%.1f,%.1f\n", profondeur * 2,
                          "", noeud->type != NULL ? noeud->type : "",
                          noeud->texte != NULL ? noeud->texte : "", noeud->x,
                          noeud->y, noeud->largeur, noeud->hauteur);
    for (size_t i = 0; i < noeud->nombre_enfants; i++) {
        empiler_arbre(noeud->enfants[i], t, profondeur + 1);
    }
}

static char *empreinte_arbre(const char *source, const char *nom)
{
    PageHote hote;
    PageRuntime *rt;
    PageTampon t;

    page_tampon_init(&t);
    memset(&hote, 0, sizeof hote);
    hote.autoriser_fichiers = true;
    rt = page_runtime_creer(&hote);
    if (rt == NULL) {
        return NULL;
    }
    if (page_runtime_charger_source(rt, source, nom)) {
        page_runtime_definir_taille(rt, 900, 700);
        page_runtime_construire(rt);
        page_disposer_arbre(rt, NULL);
        empiler_arbre(page_runtime_racine(rt), &t, 0);
    }
    page_runtime_liberer(rt);
    return t.donnees;
}

static void tester_equivalence_page_lui(void)
{
    static const char *PAGE_SRC =
        "page \"Équivalence\" fond \"#0b1020\"\n"
        "  colonne marge 24 espace 12\n"
        "    titre \"Titre\" taille 24 gras marge_bas 6\n"
        "    texte \"Corps\" interligne 1.8\n"
        "    vide 8\n"
        "    filet\n"
        "    carte \"Boîte\" fond \"#101820\" bord 1 marge 16 espace 8\n"
        "      champ \"Nom\" nom compte secret\n"
        "      bouton \"Valider\" action /valider methode post ton primaire\n"
        "    fin\n"
        "    metrique \"站点\" \"12\" \"在线\"\n"
        "    tableau \"站点\" \"海域\"\n"
        "      rangee \"A\" \"东海\"\n"
        "    fin\n"
        "  fin\n";
    static const char *LUI_SRC =
        "PAGE|fond=#0b1020|Équivalence\n"
        "COL|marge=24,espace=12\n"
        "TITRE|taille=24,gras=1,marge_bas=6|Titre\n"
        "TEXTE|interligne=1.8|Corps\n"
        "VIDE||8\n"
        "FILET|\n"
        "CARTE|fond=#101820,bord=1,marge=16,espace=8|Boîte\n"
        "CHAMP|nom=compte,secret=1|Nom\n"
        "BTN|action=/valider,methode=post,ton=primaire|Valider\n"
        "FIN\n"
        "METRIQUE||站点\x1f" "12\x1f" "在线\n"
        "TAB||站点\x1f" "海域\n"
        "RANGEE||A\x1f" "东海\n"
        "FIN\n"
        "FIN\n"
        "FINPAGE\n";
    char *gauche = empreinte_arbre(PAGE_SRC, "equivalence.page");
    char *droite = empreinte_arbre(LUI_SRC, "equivalence.lui");

    if (gauche == NULL || droite == NULL) {
        echec("équivalence .page/.lui", "arbre non construit");
    } else if (strcmp(gauche, droite) != 0) {
        echec("équivalence .page/.lui", "les deux arbres diffèrent");
    } else {
        ok("équivalence .page/.lui (arbres identiques)");
    }
    free(gauche);
    free(droite);
}

static void tester_bord_numerique_lui(void)
{
    static const char *SOURCE =
        "PAGE|T\nCARTE|bord=1,marge=18|C\nTEXTE||t\nFIN\nFINPAGE\n";
    PageDocument *doc = page_lui_analyser(SOURCE, "bord.lui");

    if (doc == NULL) {
        echec("bord numérique .lui", erreur_message_courant());
        return;
    }
    {
        PageModele *carte = doc->racine[0]->enfants[0];

        /* « bord=1 » doit rester un nombre 1, pas un booléen */
        if (carte->nombre_attributs < 1 ||
            carte->attributs[0].valeurs[0].genre != PAGE_V_NOMBRE ||
            carte->attributs[0].valeurs[0].nombre != 1) {
            echec("bord numérique .lui", "« bord=1 » lu comme un booléen");
        } else {
            ok("bord numérique .lui (nombre conservé)");
        }
    }
    page_document_liberer(doc);
}

/* ------------------------------------------------------------------
 * Soumission déclarative : un bouton « action + champs » doit envoyer les
 * valeurs des champs nommés et charger la page renvoyée.
 * ------------------------------------------------------------------ */
typedef struct {
    char *methode;
    char *url;
    char *corps;
    int appels;
} HoteFactice;

static char *requete_factice(void *contexte, const char *methode,
                             const char *url, const char *corps,
                             const char *entetes)
{
    HoteFactice *h = contexte;
    char *reponse;

    (void)entetes;
    h->appels++;
    free(h->methode);
    free(h->url);
    free(h->corps);
    h->methode = page_dupliquer(methode != NULL ? methode : "");
    h->url = page_dupliquer(url != NULL ? url : "");
    h->corps = page_dupliquer(corps != NULL ? corps : "");

    /* Le service répond par un document de page : c’est ce que le
     * navigateur doit charger à la place du formulaire. */
    /* Deux enveloppes possibles : le document directement, ou un JSON qui
     * le porte dans son champ « corps ». On teste la seconde. */
    reponse = page_dupliquer(
        "{\"statut\":200,\"corps\":\"{\\\"statut\\\":200,"
        "\\\"corps\\\":\\\"PAGE|fond=#111|Bienvenue\\\\n"
        "TEXTE||Bonjour\\\\nFINPAGE\\\\n\\\"}\"}");
    return reponse;
}

static void tester_soumission_formulaire(void)
{
    static const char *SOURCE =
        "PAGE|Titre|Formulaire\n"
        "COL|marge=20\n"
        "CHAMP|nom=compte,valeur=admin|账号\n"
        "CHAMP|nom=mot_de_passe,valeur=a b&c|口令\n"
        "BTN|action=/connexion.lui,methode=post,champs=compte%2Cmot_de_passe|进入\n"
        "FIN\nFINPAGE\n";
    HoteFactice hote;
    PageHote contrat;
    PageRuntime *rt;
    PageNoeud *bouton;
    PageEvenement evenement;
    char *texte;

    memset(&hote, 0, sizeof hote);
    memset(&contrat, 0, sizeof contrat);
    contrat.contexte = &hote;
    contrat.requete = requete_factice;
    contrat.autoriser_reseau = true;
    contrat.autoriser_fichiers = true;

    rt = page_runtime_creer(&contrat);
    if (rt == NULL || !page_runtime_charger_source(rt, SOURCE, "form.lui")) {
        echec("soumission de formulaire", "page non chargée");
        page_runtime_liberer(rt);
        return;
    }
    page_runtime_definir_taille(rt, 800, 600);
    page_runtime_construire(rt);
    bouton = premier_noeud_de_type(page_runtime_racine(rt), "bouton");
    if (bouton == NULL) {
        echec("soumission de formulaire", "bouton absent");
        page_runtime_liberer(rt);
        return;
    }
    page_noeud_dispatch(rt, bouton, "au_clic");

    if (hote.appels != 1) {
        echec("soumission de formulaire", "aucune requête envoyée");
    } else if (!page_texte_egal(hote.methode, "post") ||
               !page_texte_egal(hote.url, "/connexion.lui")) {
        echec("soumission de formulaire", "méthode ou URL incorrecte");
    } else if (!page_texte_egal(hote.corps,
                                "compte=admin&mot_de_passe=a+b%26c")) {
        echec("soumission de formulaire", hote.corps);
    } else {
        /* un événement réel charge la page différée */
        memset(&evenement, 0, sizeof evenement);
        evenement.type = PAGE_EV_REDIMENSION;
        evenement.largeur_fenetre = 800;
        evenement.hauteur_fenetre = 600;
        page_runtime_evenement(rt, &evenement);
        texte = NULL;
        if (page_runtime_document(rt) != NULL) {
            texte = page_runtime_document(rt)->titre;
        }
        if (texte == NULL || !page_texte_egal(texte, "Bienvenue")) {
            echec("soumission de formulaire", "page de réponse non chargée");
        } else {
            ok("soumission déclarative (corps, méthode et page rechargée)");
        }
    }
    free(hote.methode);
    free(hote.url);
    free(hote.corps);
    page_runtime_liberer(rt);
}

/* Un champ déclaratif n’a pas d’état : la valeur tapée doit survivre aux
 * reconstructions de l’arbre et rester distincte de l’étiquette. */
static void tester_saisie_declarative(void)
{
    static const char *SOURCE =
        "PAGE|T|Formulaire\nCOL|\nCHAMP|nom=compte|账号\nFIN\nFINPAGE\n";
    PageHote hote;
    PageRuntime *rt;
    PageNoeud *champ;
    PageEvenement e;
    uint64_t cle;

    memset(&hote, 0, sizeof hote);
    hote.autoriser_reseau = true;
    rt = page_runtime_creer(&hote);
    if (rt == NULL || !page_runtime_charger_source(rt, SOURCE, "saisie.lui")) {
        echec("saisie déclarative", "page non chargée");
        page_runtime_liberer(rt);
        return;
    }
    page_runtime_definir_taille(rt, 800, 600);
    page_runtime_construire(rt);
    /* la géométrie est nécessaire pour viser le champ */
    page_disposer_arbre(rt, NULL);
    champ = premier_noeud_de_type(page_runtime_racine(rt), "champ");
    if (champ == NULL) {
        echec("saisie déclarative", "champ absent");
        page_runtime_liberer(rt);
        return;
    }
    cle = champ->cle;
    memset(&e, 0, sizeof e);
    e.type = PAGE_EV_MOUSE_DOWN;
    e.x = champ->x + 10;
    e.y = champ->y + champ->hauteur / 2;
    page_runtime_evenement(rt, &e);
    memset(&e, 0, sizeof e);
    e.type = PAGE_EV_TEXTE;
    e.texte = "admin";
    page_runtime_evenement(rt, &e);

    champ = page_arbre_trouver_cle(page_runtime_racine(rt), cle);
    if (champ == NULL) {
        echec("saisie déclarative", "nœud perdu après reconstruction");
    } else if (page_noeud_saisie(champ) == NULL ||
               !page_texte_egal(page_noeud_saisie(champ), "admin")) {
        echec("saisie déclarative",
              page_noeud_saisie(champ) != NULL ? page_noeud_saisie(champ)
                                              : "(vide)");
    } else if (champ->texte != NULL && page_texte_egal(champ->texte, "admin")) {
        echec("saisie déclarative", "la saisie a écrasé l’étiquette");
    } else {
        ok("saisie déclarative (valeur conservée, étiquette intacte)");
    }
    page_runtime_liberer(rt);
}

/* Frappe caractère par caractère : l’ordre doit être conservé. Le curseur
 * était reclampé sur la longueur de l’étiquette, ce qui faisait insérer les
 * lettres au mauvais endroit (« adnim » au lieu de « admin »). */
static void tester_frappe_ordonnee(void)
{
    static const char *SOURCE =
        "PAGE|T|Connexion\nCOL|\nCHAMP|nom=compte|账号\nFIN\nFINPAGE\n";
    static const char *LETTRES = "admin";
    PageHote hote;
    PageRuntime *rt;
    PageNoeud *champ;
    PageEvenement e;
    uint64_t cle;
    char obtenu[32] = "";

    memset(&hote, 0, sizeof hote);
    hote.autoriser_reseau = true;
    rt = page_runtime_creer(&hote);
    if (rt == NULL || !page_runtime_charger_source(rt, SOURCE, "frappe.lui")) {
        echec("frappe ordonnée", "page non chargée");
        page_runtime_liberer(rt);
        return;
    }
    page_runtime_definir_taille(rt, 800, 600);
    page_runtime_construire(rt);
    page_disposer_arbre(rt, NULL);
    champ = premier_noeud_de_type(page_runtime_racine(rt), "champ");
    if (champ == NULL) {
        echec("frappe ordonnée", "champ absent");
        page_runtime_liberer(rt);
        return;
    }
    cle = champ->cle;
    memset(&e, 0, sizeof e);
    e.type = PAGE_EV_MOUSE_DOWN;
    e.x = champ->x + 10;
    e.y = champ->y + champ->hauteur / 2;
    page_runtime_evenement(rt, &e);

    for (size_t i = 0; LETTRES[i] != '\0'; i++) {
        char une[2];

        une[0] = LETTRES[i];
        une[1] = '\0';
        memset(&e, 0, sizeof e);
        e.type = PAGE_EV_TEXTE;
        e.texte = une;
        page_runtime_evenement(rt, &e);
    }

    champ = page_arbre_trouver_cle(page_runtime_racine(rt), cle);
    if (champ != NULL && page_noeud_saisie(champ) != NULL) {
        snprintf(obtenu, sizeof obtenu, "%s", page_noeud_saisie(champ));
    }
    if (strcmp(obtenu, "admin") != 0) {
        echec("frappe ordonnée", obtenu[0] != '\0' ? obtenu : "(vide)");
    } else {
        ok("frappe ordonnée (« admin » conservé)");
    }
    page_runtime_liberer(rt);
}

int main(void)
{
    printf("== Formats .lui et .page ==\n");
    tester_detection();
    tester_lui();
    tester_lui_invalide();
    tester_page();
    tester_page_options();
    tester_options_typographiques();
    tester_interligne_mise_en_page();
    tester_equivalence_page_lui();
    tester_bord_numerique_lui();
    tester_saisie_declarative();
    tester_frappe_ordonnee();
    tester_soumission_formulaire();
    tester_page_invalide();
    tester_chargement();
    tester_lucp_intact();
    if (echecs != 0) {
        fprintf(stderr, "%d échec(s)\n", echecs);
        return 1;
    }
    printf("  ok   contrôles de format terminés\n");
    return 0;
}
