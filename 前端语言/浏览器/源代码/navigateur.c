/* ============================================================
 * navigateur.c —— Navigateur Luciole
 *
 * Navigateur natif dédié au langage d’interface Luciole. La barre
 * d’onglets, la barre d’adresse, l’inspecteur et les pages sont dessinés
 * par le moteur Luciole et la couche CoreGraphics du projet. Aucun
 * moteur web, aucun HTML/CSS/JavaScript n’intervient.
 * ============================================================ */

#include "fenetre.h"
#include "page_dessin.h"
#include "page_disposition.h"
#include "page_json.h"
#include "page_runtime.h"
#include "page_runtime_interne.h"
#include "page_util.h"
#include "rendu_cg.h"
#include "reseau.h"
#include "systeme.h"
#include "websocket.h"

#include <CoreFoundation/CoreFoundation.h>

#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <sys/stat.h>
#include <unistd.h>

#define H_ONGLETS 34.0
#define H_OUTILS 52.0
#define H_CHROME (H_ONGLETS + H_OUTILS)
#define LARGEUR_ONGLET 208.0
#define LARGEUR_INSPECTEUR 430.0
#define MAX_ONGLETS 12

typedef struct Onglet Onglet;

typedef struct {
    char *titre;
    char *url;
} MarquePage;

typedef struct {
    FenetreMac *fenetre;
    Onglet **onglets;
    size_t nombre_onglets;
    size_t actif;

    char *adresse_edition;
    bool edition_adresse;
    size_t curseur_adresse;

    bool inspecteur;
    bool panneau_marque_pages;
    bool panneau_parametres;

    MarquePage *marque_pages;
    size_t nombre_marque_pages;

    char **journal;
    size_t nombre_journal;
    char **reseau;
    size_t nombre_reseau;

    double largeur;
    double hauteur;
    PageRenduCg *rendu;
    PageListeDessin chrome;
    PageListeDessin page;
    PageListeDessin panneau;
    char *capture_path;
} Navigateur;

struct Onglet {
    Navigateur *navigateur;
    PageRuntime *runtime;
    PageHote hote;
    char *url;
    char *titre;
    char *source;
    char *origine;
    bool local;
    bool charge;
    char *erreur;

    char **historique;
    size_t nombre_historique;
    size_t position_historique;

    /* Une page ne peut pas être détruite pendant qu’elle s’exécute : la
     * navigation demandée par « naviguer » est mémorisée puis appliquée
     * après le retour de l’événement. */
    char *navigation_differee;
};

/* ------------------------------------------------------------------
 * Utilitaires
 * ------------------------------------------------------------------ */
static void journaliser(Navigateur *n, char ***liste, size_t *nombre,
                        const char *message)
{
    char **nouveaux;
    size_t total;

    if (message == NULL) {
        return;
    }
    total = (*nombre + 1) * sizeof *nouveaux;
    nouveaux = realloc(*liste, total);
    if (nouveaux == NULL) {
        return;
    }
    *liste = nouveaux;
    (*liste)[(*nombre)++] = page_dupliquer(message);
    while (*nombre > 80) {
        free((*liste)[0]);
        memmove(*liste, *liste + 1, (*nombre - 1) * sizeof **liste);
        (*nombre)--;
    }
}


static bool commence_par(const char *texte, const char *prefixe)
{
    return texte != NULL && prefixe != NULL &&
           strncmp(texte, prefixe, strlen(prefixe)) == 0;
}

static char *concatener(const char *a, const char *b)
{
    size_t la = a != NULL ? strlen(a) : 0;
    size_t lb = b != NULL ? strlen(b) : 0;
    char *r = malloc(la + lb + 1);

    if (r == NULL) {
        return NULL;
    }
    if (a != NULL) memcpy(r, a, la);
    if (b != NULL) memcpy(r + la, b, lb);
    r[la + lb] = '\0';
    return r;
}

static char *chemin_config(const char *nom)
{
    const char *home = getenv("HOME");
    char *dossier;
    char *chemin;
    char commande[512];

    if (home == NULL) {
        return NULL;
    }
    dossier = concatener(home, "/.luciole-navigateur");
    if (dossier == NULL) {
        return NULL;
    }
    snprintf(commande, sizeof commande, "mkdir -p '%s' 2>/dev/null", dossier);
    if (system(commande) != 0) {
        /* le dossier existe peut-être déjà ; l’écriture échouera proprement */
    }
    chemin = concatener(dossier, nom);
    free(dossier);
    return chemin;
}

/* ------------------------------------------------------------------
 * Cookies
 *
 * Le navigateur n’embarque aucun moteur web : les cookies échangés avec un
 * serveur sont conservés dans ~/.luciole-navigateur/cookies.tsv, une ligne
 * « nom<TAB>valeur » par cookie. Le fichier est relu au démarrage, ce qui
 * permet de rejouer une session authentifiée (captures, documentation), et
 * il est mis à jour à chaque en-tête « Set-Cookie » reçu.
 * ------------------------------------------------------------------ */
typedef struct {
    char *nom;
    char *valeur;
} CookieLuciole;

static CookieLuciole *cookies = NULL;
static size_t nombre_cookies = 0;

static void cookies_ajouter(const char *nom, const char *valeur)
{
    size_t i;
    CookieLuciole *nouveaux;

    if (nom == NULL || valeur == NULL || nom[0] == '\0') {
        return;
    }
    for (i = 0; i < nombre_cookies; i++) {
        if (strcmp(cookies[i].nom, nom) == 0) {
            free(cookies[i].valeur);
            cookies[i].valeur = page_dupliquer(valeur);
            return;
        }
    }
    nouveaux = realloc(cookies, (nombre_cookies + 1) * sizeof *nouveaux);
    if (nouveaux == NULL) {
        return;
    }
    cookies = nouveaux;
    cookies[nombre_cookies].nom = page_dupliquer(nom);
    cookies[nombre_cookies].valeur = page_dupliquer(valeur);
    nombre_cookies++;
}

static void cookies_fichier_ecrire(void)
{
    char *chemin = chemin_config("/cookies.tsv");
    FILE *f;
    size_t i;

    if (chemin == NULL) {
        return;
    }
    f = fopen(chemin, "w");
    if (f != NULL) {
        for (i = 0; i < nombre_cookies; i++) {
            fprintf(f, "%s\t%s\n", cookies[i].nom, cookies[i].valeur);
        }
        fclose(f);
    }
    free(chemin);
}

static void cookies_fichier_lire(void)
{
    char *chemin = chemin_config("/cookies.tsv");
    FILE *f;
    char ligne[4096];

    if (chemin == NULL) {
        return;
    }
    f = fopen(chemin, "r");
    if (f != NULL) {
        while (fgets(ligne, sizeof ligne, f) != NULL) {
            char *tab = strchr(ligne, '\t');
            char *fin;

            if (tab == NULL) {
                continue;
            }
            *tab = '\0';
            fin = strchr(tab + 1, '\n');
            if (fin != NULL) {
                *fin = '\0';
            }
            cookies_ajouter(ligne, tab + 1);
        }
        fclose(f);
    }
    free(chemin);
}

static void cookies_liberer(void)
{
    size_t i;

    for (i = 0; i < nombre_cookies; i++) {
        free(cookies[i].nom);
        free(cookies[i].valeur);
    }
    free(cookies);
    cookies = NULL;
    nombre_cookies = 0;
}

/* Construit « Cookie: a=b; c=d » ou NULL si aucun cookie n’est connu. */
static char *cookies_entete(void)
{
    size_t i;
    size_t taille = sizeof("Cookie: ");
    char *entete;

    if (nombre_cookies == 0) {
        return NULL;
    }
    for (i = 0; i < nombre_cookies; i++) {
        taille += strlen(cookies[i].nom) + strlen(cookies[i].valeur) + 3;
    }
    entete = malloc(taille);
    if (entete == NULL) {
        return NULL;
    }
    strcpy(entete, "Cookie: ");
    for (i = 0; i < nombre_cookies; i++) {
        if (i > 0) {
            strcat(entete, "; ");
        }
        strcat(entete, cookies[i].nom);
        strcat(entete, "=");
        strcat(entete, cookies[i].valeur);
    }
    return entete;
}

/* Mémorise les cookies d’un « Set-Cookie » présent dans la réponse JSON
 * rendue par la couche réseau ({"entetes": {"Set-Cookie": "…"}}). */
static void cookies_absorber(const char *reponse)
{
    char *erreur = NULL;
    Valeur racine;
    const Valeur *entetes;
    const Valeur *entete = NULL;
    const char *texte;
    const char *point_virgule;
    char *nom;
    char *valeur;
    char *egal;
    size_t longueur;

    if (reponse == NULL) {
        return;
    }
    racine = page_json_analyser(reponse, strlen(reponse), &erreur);
    if (erreur != NULL) {
        free(erreur);
    }
    if (racine.type != V_DICTIONNAIRE) {
        valeur_liberer(&racine);
        return;
    }
    entetes = dictionnaire_chercher(racine.comme.objet, "entetes");
    if (entetes != NULL && entetes->type == V_DICTIONNAIRE) {
        entete = dictionnaire_chercher(entetes->comme.objet, "Set-Cookie");
        if (entete == NULL || entete->type != V_TEXTE) {
            entete = dictionnaire_chercher(entetes->comme.objet, "set-cookie");
        }
    }
    if (entete == NULL || entete->type != V_TEXTE) {
        valeur_liberer(&racine);
        return;
    }
    texte = entete->comme.texte.donnees;
    point_virgule = strchr(texte, ';');
    longueur = point_virgule != NULL ? (size_t)(point_virgule - texte)
                                     : strlen(texte);
    nom = malloc(longueur + 1);
    if (nom != NULL) {
        memcpy(nom, texte, longueur);
        nom[longueur] = '\0';
        egal = strchr(nom, '=');
        if (egal != NULL) {
            *egal = '\0';
            valeur = egal + 1;
            if (nom[0] != '\0' && valeur[0] != '\0') {
                cookies_ajouter(nom, valeur);
                cookies_fichier_ecrire();
            }
        }
        free(nom);
    }
    valeur_liberer(&racine);
}

/* Récupère une page distante en envoyant les cookies connus. La couche
 * réseau suit les redirections : le corps renvoyé est celui de la page
 * finale, ce qui permet au serveur de protéger les pages natives par une
 * redirection vers la page de connexion. */
static char *lire_page_http(const char *url, char **erreur)
{
    char *cookie = cookies_entete();
    char *brut = reseau_requete("GET", url, NULL, cookie != NULL ? cookie : "",
                                30);
    char *resultat = NULL;

    free(cookie);
    if (brut == NULL) {
        if (erreur != NULL) {
            *erreur = page_dupliquer("Requête HTTP impossible.");
        }
        return NULL;
    }
    cookies_absorber(brut);
    {
        char *erreur_json = NULL;
        Valeur reponse = page_json_analyser(brut, strlen(brut), &erreur_json);

        free(erreur_json);
        if (reponse.type == V_DICTIONNAIRE) {
            const Valeur *statut = dictionnaire_chercher(reponse.comme.objet, "statut");
            const Valeur *corps = dictionnaire_chercher(reponse.comme.objet, "corps");

            if (corps != NULL && corps->type == V_TEXTE &&
                statut != NULL && statut->type == V_NOMBRE &&
                statut->comme.nombre >= 200 && statut->comme.nombre < 400) {
                resultat = page_dupliquer(corps->comme.texte.donnees);
            } else if (erreur != NULL) {
                *erreur = page_dupliquer("Le serveur a renvoyé une erreur.");
            }
        }
        valeur_liberer(&reponse);
    }
    free(brut);
    return resultat;
}

/* ------------------------------------------------------------------
 * Dessin de l’interface du navigateur
 * ------------------------------------------------------------------ */
static void chrome_rect(PageListeDessin *l, double x, double y, double w,
                        double h, PageCouleur c, double rayon)
{
    PageCommande *cmd = page_liste_dessin_ajouter(
        l, rayon > 0 ? PAGE_DESSIN_RECT_ARRONDI : PAGE_DESSIN_RECT);

    if (cmd != NULL) {
        cmd->x = x; cmd->y = y; cmd->largeur = w; cmd->hauteur = h;
        cmd->couleur = c;
        cmd->rayon = rayon;
    }
}

static void chrome_contour(PageListeDessin *l, double x, double y, double w,
                           double h, PageCouleur c, double bord, double rayon)
{
    PageCommande *cmd = page_liste_dessin_ajouter(
        l, rayon > 0 ? PAGE_DESSIN_RECT_ARRONDI : PAGE_DESSIN_RECT);

    if (cmd != NULL) {
        cmd->x = x; cmd->y = y; cmd->largeur = w; cmd->hauteur = h;
        cmd->couleur = c;
        cmd->rayon = rayon;
        cmd->bord = bord;
        cmd->remplir = false;
    }
}

static void chrome_texte(PageListeDessin *l, const char *texte, double x,
                         double y, double w, double taille, PageCouleur c,
                         bool gras)
{
    PageCommande *cmd = page_liste_dessin_ajouter(l, PAGE_DESSIN_TEXTE);

    if (cmd != NULL && texte != NULL) {
        cmd->texte = page_dupliquer(texte);
        cmd->police = page_dupliquer("Menlo");
        cmd->taille = taille;
        cmd->gras = gras;
        cmd->couleur = c;
        cmd->x = x;
        cmd->y = y;
        cmd->largeur = w;
        cmd->hauteur = taille * 1.35;
        cmd->alignement = PAGE_TEXTE_GAUCHE;
    }
}

static void chrome_icone(PageListeDessin *l, const char *icone, double cx,
                         double cy, double taille, PageCouleur c)
{
    chrome_texte(l, icone, cx - 10, cy - taille * 0.62, 20, taille, c, false);
}

static PageCouleur couleur(double r, double g, double b, double a)
{
    return page_couleur_rgba(r, g, b, a);
}

static const char *titre_onglet(const Onglet *o)
{
    if (o == NULL) {
        return "Nouvel onglet";
    }
    if (o->titre != NULL && o->titre[0] != '\0') {
        return o->titre;
    }
    return o->url != NULL ? o->url : "Nouvel onglet";
}

/* Le titre de l’onglet suit le titre courant de la page : une page peut
 * changer de titre après son chargement initial (navigation interne), et
 * le chrome ne doit jamais rester sur une valeur vide. */
static void synchroniser_titres(Navigateur *n)
{
    size_t i;

    for (i = 0; i < n->nombre_onglets; i++) {
        Onglet *o = n->onglets[i];
        const char *titre = o->runtime != NULL ? page_runtime_titre(o->runtime)
                                               : NULL;

        if (getenv("LUCIOLE_DEBUG_TITRE") != NULL) {
            fprintf(stderr, "[titre] rt=%.60s (%zu) o=%s (%zu)\n",
                    titre != NULL ? titre : "(nul)",
                    titre != NULL ? strlen(titre) : 0,
                    o->titre != NULL ? o->titre : "(nul)",
                    o->titre != NULL ? strlen(o->titre) : 0);
        }
        if (titre != NULL && titre[0] != '\0' &&
            (o->titre == NULL || strcmp(o->titre, titre) != 0)) {
            free(o->titre);
            o->titre = page_dupliquer(titre);
        }
    }
}

static void dessiner_chrome(Navigateur *n)
{
    double l = n->largeur;
    PageCouleur texte = couleur(0.90, 0.93, 0.96, 1);
    PageCouleur doux = couleur(0.55, 0.62, 0.70, 1);

    page_liste_dessin_liberer(&n->chrome);
    page_liste_dessin_init(&n->chrome);
    synchroniser_titres(n);
    chrome_rect(&n->chrome, 0, 0, l, H_ONGLETS, couleur(0.055, 0.075, 0.105, 1), 0);
    chrome_rect(&n->chrome, 0, H_ONGLETS, l, H_OUTILS,
                couleur(0.075, 0.10, 0.14, 1), 0);
    chrome_rect(&n->chrome, 0, H_CHROME - 1, l, 1,
                couleur(1, 1, 1, 0.06), 0);

    /* onglets */
    {
        double x = 10;
        double hauteur = H_ONGLETS - 5;

        for (size_t i = 0; i < n->nombre_onglets && x < l - 50; i++) {
            Onglet *o = n->onglets[i];
            bool actif = i == n->actif;
            PageCouleur fond = actif ? couleur(0.10, 0.14, 0.19, 1)
                                     : couleur(0.07, 0.09, 0.12, 1);
            char titre[160];

            {
                /* Troncature par caractères, pas par octets : couper
                 * « 能力封装… » au milieu d’un caractère UTF-8 donnait une
                 * chaîne invalide, et l’onglet s’affichait vide. */
                const char *source = titre_onglet(o);
                size_t caracteres = page_utf8_longueur(source);

                if (caracteres > 15) {
                    size_t octets = page_utf8_octets(source, 15);

                    if (octets >= sizeof titre - 4) {
                        octets = sizeof titre - 5;
                    }
                    memcpy(titre, source, octets);
                    titre[octets] = '\0';
                    strcat(titre, "…");
                } else {
                    snprintf(titre, sizeof titre, "%s", source);
                }
            }
            chrome_rect(&n->chrome, x, 5, LARGEUR_ONGLET, hauteur, fond, 7);
            if (actif) {
                chrome_rect(&n->chrome, x, H_ONGLETS - 2, LARGEUR_ONGLET, 2,
                            couleur(0.30, 0.63, 1, 1), 0);
            }
            chrome_texte(&n->chrome, titre, x + 12, 11, LARGEUR_ONGLET - 40, 12,
                         actif ? texte : doux, false);
            chrome_icone(&n->chrome, "×", x + LARGEUR_ONGLET - 16, H_ONGLETS / 2,
                         14, doux);
            x += LARGEUR_ONGLET + 4;
        }
        chrome_icone(&n->chrome, "+", x + 12, H_ONGLETS / 2, 17, doux);
    }

    /* barre d’outils */
    {
        double y = H_ONGLETS + H_OUTILS / 2;

        chrome_icone(&n->chrome, "←", 26, y, 18, doux);
        chrome_icone(&n->chrome, "→", 58, y, 18, doux);
        chrome_icone(&n->chrome, "↻", 90, y, 18, doux);

        chrome_rect(&n->chrome, 118, H_ONGLETS + 9, l - 118 - 270, H_OUTILS - 18,
                    couleur(0.045, 0.065, 0.09, 1), 8);
        chrome_contour(&n->chrome, 118, H_ONGLETS + 9, l - 118 - 270,
                       H_OUTILS - 18, couleur(1, 1, 1, 0.10), 1, 8);
        {
            const char *adresse = n->edition_adresse
                                      ? (n->adresse_edition != NULL ? n->adresse_edition : "")
                                      : (n->nombre_onglets > 0 && n->onglets[n->actif]->url != NULL
                                             ? n->onglets[n->actif]->url
                                             : "luciole://accueil");
            PageCouleur c = n->edition_adresse ? texte : couleur(0.72, 0.79, 0.87, 1);

            chrome_texte(&n->chrome, adresse, 130, H_ONGLETS + 18,
                         l - 118 - 290, 13, c, false);
            if (n->edition_adresse) {
                double curseur = (double)n->curseur_adresse * 7.2;
                chrome_rect(&n->chrome, 130 + curseur, H_ONGLETS + 18, 1.5, 17,
                            couleur(0.30, 0.63, 1, 1), 0);
            }
        }
        chrome_icone(&n->chrome, "📂", l - 252, y, 16, doux);
        chrome_icone(&n->chrome, "☆", l - 214, y, 18, doux);
        chrome_icone(&n->chrome, "▤", l - 176, y, 17, doux);
        chrome_icone(&n->chrome, "⚙", l - 138, y, 17, doux);
        chrome_icone(&n->chrome, "☰", l - 100, y, 17, doux);
    }
}

static void dessiner_panneau_marque_pages(Navigateur *n)
{
    double largeur = 340;
    double y = H_CHROME + 8;
    double hauteur = n->hauteur - y - 20;

    page_liste_dessin_liberer(&n->panneau);
    page_liste_dessin_init(&n->panneau);
    chrome_rect(&n->panneau, 12, y, largeur, hauteur,
                couleur(0.08, 0.105, 0.145, 0.98), 10);
    chrome_contour(&n->panneau, 12, y, largeur, hauteur,
                   couleur(1, 1, 1, 0.12), 1, 10);
    chrome_texte(&n->panneau, "Marque-pages", 28, y + 14, largeur - 40, 15,
                 couleur(0.92, 0.95, 0.98, 1), true);
    chrome_texte(&n->panneau, "clic pour ouvrir · ☆ pour ajouter", 28, y + 36,
                 largeur - 40, 10, couleur(0.55, 0.62, 0.70, 1), false);
    for (size_t i = 0; i < n->nombre_marque_pages; i++) {
        double ly = y + 62 + (double)i * 34;

        if (ly > y + hauteur - 40) {
            break;
        }
        chrome_rect(&n->panneau, 20, ly, largeur - 16, 30,
                    couleur(1, 1, 1, 0.04), 6);
        chrome_texte(&n->panneau, n->marque_pages[i].titre, 30, ly + 7,
                     largeur - 36, 12, couleur(0.88, 0.92, 0.96, 1), false);
        chrome_texte(&n->panneau, n->marque_pages[i].url, 30, ly + 20,
                     largeur - 36, 8.5, couleur(0.52, 0.60, 0.68, 1), false);
    }
    if (n->nombre_marque_pages == 0) {
        chrome_texte(&n->panneau, "Aucun marque-page pour l’instant.",
                     28, y + 70, largeur - 40, 12,
                     couleur(0.60, 0.66, 0.74, 1), false);
    }
}

static void dessiner_parametres(Navigateur *n)
{
    double l = 430, h = 300;
    double x = (n->largeur - l) / 2;
    double y = (n->hauteur - h) / 2;

    page_liste_dessin_liberer(&n->panneau);
    page_liste_dessin_init(&n->panneau);
    chrome_rect(&n->panneau, 0, 0, n->largeur, n->hauteur,
                couleur(0, 0, 0, 0.45), 0);
    chrome_rect(&n->panneau, x, y, l, h, couleur(0.09, 0.12, 0.16, 1), 12);
    chrome_contour(&n->panneau, x, y, l, h, couleur(1, 1, 1, 0.14), 1, 12);
    chrome_texte(&n->panneau, "Paramètres du navigateur", x + 24, y + 20,
                 l - 80, 17, couleur(0.93, 0.96, 0.99, 1), true);
    chrome_texte(&n->panneau,
                 "Moteur : Luciole Render Engine (C99, CoreGraphics/CoreText)",
                 x + 24, y + 58, l - 48, 11, couleur(0.65, 0.72, 0.80, 1), false);
    chrome_texte(&n->panneau,
                 "Pages : sources .lucp, .page et .lui · aucun HTML/CSS/JS",
                 x + 24, y + 80, l - 48, 11, couleur(0.65, 0.72, 0.80, 1), false);
    chrome_texte(&n->panneau,
                 "Sécurité : fichiers locaux interdits aux pages distantes",
                 x + 24, y + 102, l - 48, 11, couleur(0.65, 0.72, 0.80, 1), false);
    chrome_texte(&n->panneau,
                 "Réseau : HTTP(S) via le système · TLS vérifié",
                 x + 24, y + 124, l - 48, 11, couleur(0.65, 0.72, 0.80, 1), false);
    chrome_texte(&n->panneau,
                 "Raccourcis : ⌘O ouvrir · ⌘S enregistrer · ⌘L adresse",
                 x + 24, y + 146, l - 48, 11, couleur(0.65, 0.72, 0.80, 1), false);
    chrome_texte(&n->panneau, "Stockage et marque-pages : ~/.luciole-navigateur",
                 x + 24, y + 168, l - 48, 11, couleur(0.65, 0.72, 0.80, 1), false);
    chrome_texte(&n->panneau, "Fermer (clic ou Échap)", x + 24, y + h - 38,
                 l - 48, 12, couleur(0.55, 0.63, 0.72, 1), false);
}

static void dessiner_erreur(Navigateur *n, Onglet *o)
{
    PageCouleur texte = couleur(0.92, 0.95, 0.98, 1);
    PageCouleur doux = couleur(0.62, 0.69, 0.78, 1);
    double x = 60, y = H_CHROME + 50, l = n->largeur - 120;

    chrome_rect(&n->page, x, y, l, 190, couleur(0.10, 0.08, 0.10, 1), 12);
    chrome_contour(&n->page, x, y, l, 190, couleur(0.90, 0.30, 0.32, 0.45), 1, 12);
    chrome_texte(&n->page, "La page n’a pas pu être chargée", x + 26, y + 22,
                 l - 52, 18, couleur(0.98, 0.72, 0.72, 1), true);
    chrome_texte(&n->page, o->erreur != NULL ? o->erreur : "Erreur inconnue",
                 x + 26, y + 62, l - 52, 12, texte, false);
    chrome_texte(&n->page,
                 "Luciole Browser n’exécute que des pages Luciole natives "
                 "(.lucp, .page, .lui). "
                 "Les pages HTML/CSS/JS ne sont pas prises en charge.",
                 x + 26, y + 108, l - 52, 12, doux, false);
    chrome_texte(&n->page, o->url != NULL ? o->url : "", x + 26, y + 148,
                 l - 52, 11, couleur(0.55, 0.62, 0.70, 1), false);
}

/* ------------------------------------------------------------------
 * Inspecteur
 * ------------------------------------------------------------------ */
static void collecter_arbre(PageNoeud *noeud, int profondeur,
                            PageListeDessin *liste, double *y, double limite,
                            double x)
{
    char ligne[512];
    const char *texte = noeud->texte != NULL ? noeud->texte : "";

    if (*y > limite) {
        return;
    }
    snprintf(ligne, sizeof ligne, "%*s%s%s%.60s", profondeur * 2, "",
             noeud->type, texte[0] != '\0' ? " · " : "", texte);
    chrome_texte(liste, ligne, x, *y, 400, 9.5,
                 couleur(0.78, 0.84, 0.90, 1), false);
    *y += 14;
    for (size_t i = 0; i < noeud->nombre_enfants; i++) {
        collecter_arbre(noeud->enfants[i], profondeur + 1, liste, y, limite, x);
    }
}

static void dessiner_inspecteur(Navigateur *n, Onglet *o)
{
    double largeur = LARGEUR_INSPECTEUR;
    double x = n->largeur - largeur;
    double y = H_CHROME;
    PageCouleur doux = couleur(0.58, 0.66, 0.75, 1);
    PageCouleur titre = couleur(0.92, 0.95, 0.98, 1);
    double curseur_y = y + 52;

    page_liste_dessin_liberer(&n->panneau);
    page_liste_dessin_init(&n->panneau);
    chrome_rect(&n->panneau, x, y, largeur, n->hauteur - y,
                couleur(0.065, 0.085, 0.115, 0.98), 0);
    chrome_rect(&n->panneau, x, y, 1, n->hauteur - y, couleur(1, 1, 1, 0.10), 0);
    chrome_texte(&n->panneau, "Inspecteur Luciole", x + 18, y + 14, largeur - 60,
                 14, titre, true);
    chrome_texte(&n->panneau, "arbre · états · journal · réseau", x + 18, y + 32,
                 largeur - 60, 9.5, doux, false);

    if (o == NULL || o->runtime == NULL) {
        chrome_texte(&n->panneau, "Aucune page active.", x + 18, y + 64,
                     largeur - 36, 11, doux, false);
        return;
    }
    chrome_texte(&n->panneau, "ARBRE", x + 18, curseur_y - 14, 100, 9,
                 couleur(0.45, 0.55, 0.65, 1), true);
    collecter_arbre(page_runtime_racine(o->runtime), 0, &n->panneau, &curseur_y,
                    y + 260, x + 18);
    curseur_y += 6;
    chrome_texte(&n->panneau, "ÉTATS", x + 18, curseur_y, 100, 9,
                 couleur(0.45, 0.55, 0.65, 1), true);
    curseur_y += 16;
    for (size_t i = 0; i < page_runtime_nombre_etats(o->runtime); i++) {
        char ligne[512];
        char *valeur = page_runtime_valeur_etat(o->runtime, i);

        snprintf(ligne, sizeof ligne, "%s = %.70s",
                 page_runtime_nom_etat(o->runtime, i),
                 valeur != NULL ? valeur : "");
        chrome_texte(&n->panneau, ligne, x + 18, curseur_y, largeur - 36, 9.5,
                     couleur(0.80, 0.86, 0.92, 1), false);
        curseur_y += 14;
        free(valeur);
    }
    curseur_y += 10;
    chrome_texte(&n->panneau, "JOURNAL", x + 18, curseur_y, 100, 9,
                 couleur(0.45, 0.55, 0.65, 1), true);
    curseur_y += 16;
    for (size_t i = 0; i < n->nombre_journal && curseur_y < n->hauteur - 80; i++) {
        chrome_texte(&n->panneau, n->journal[n->nombre_journal - 1 - i],
                     x + 18, curseur_y, largeur - 36, 9,
                     couleur(0.68, 0.75, 0.82, 1), false);
        curseur_y += 13;
    }
    curseur_y += 8;
    chrome_texte(&n->panneau, "RÉSEAU", x + 18, curseur_y, 100, 9,
                 couleur(0.45, 0.55, 0.65, 1), true);
    curseur_y += 16;
    for (size_t i = 0; i < n->nombre_reseau && curseur_y < n->hauteur - 40; i++) {
        chrome_texte(&n->panneau, n->reseau[n->nombre_reseau - 1 - i],
                     x + 18, curseur_y, largeur - 36, 8.5,
                     couleur(0.62, 0.70, 0.78, 1), false);
        curseur_y += 12;
    }
}

/* ------------------------------------------------------------------
 * Sources intégrées
 * ------------------------------------------------------------------ */
/* Page d’accueil du navigateur : volontairement vide. La fenêtre ne montre
 * que sa propre interface (onglets, barre d’adresse) ; aucun contenu
 * éditorial ni présentation du langage ne s’affiche ici. */
static void maj_titre_fenetre(Navigateur *n);

static const char *SOURCE_ACCUEIL =
    "page \"\" thème \"sombre\"\n"
    "  colonne marge 0 espace 0\n"
    "  fin\n"
    "fin\n";

/* ------------------------------------------------------------------
 * Chargement des pages
 * ------------------------------------------------------------------ */
static void onglet_liberer(Onglet *o);
static void installer_hote(Onglet *o);
static void mettre_a_jour_taille(Navigateur *n);
static void redessiner(Navigateur *n);
static void appliquer_navigation(Navigateur *n);

static char *resoudre_chemin_local(const char *adresse)
{
    char *chemin;
    struct stat st;

    if (adresse == NULL) {
        return NULL;
    }
    if (commence_par(adresse, "file://")) {
        adresse += 7;
    } else if (commence_par(adresse, "luciole://local/")) {
        adresse += strlen("luciole://local/");
    } else if (commence_par(adresse, "luciole://")) {
        adresse += strlen("luciole://");
        if (commence_par(adresse, "local/")) {
            adresse += 6;
        }
    }
    chemin = page_dupliquer(adresse);
    if (chemin == NULL) {
        return NULL;
    }
    if (stat(chemin, &st) == 0 && S_ISDIR(st.st_mode)) {
        static const char *INDEX[] = {"index.lucp", "index.page", "index.lui"};
        char *choisi = NULL;

        for (size_t i = 0; i < sizeof INDEX / sizeof INDEX[0] && choisi == NULL; i++) {
            char *candidat = concatener(chemin, "/");
            char *complet = candidat != NULL ? concatener(candidat, INDEX[i]) : NULL;
            FILE *f;

            free(candidat);
            f = complet != NULL ? fopen(complet, "r") : NULL;
            if (f != NULL) {
                fclose(f);
                choisi = complet;
            } else {
                free(complet);
            }
        }
        if (choisi == NULL) {
            choisi = concatener(chemin, "/index.lucp");
        }
        free(chemin);
        chemin = choisi;
    }
    return chemin;
}

static char *origine_depuis_url(const char *url)
{
    const char *debut;
    const char *fin;

    if (url == NULL) {
        return NULL;
    }
    debut = strstr(url, "://");
    if (debut == NULL) {
        return NULL;
    }
    debut += 3;
    fin = strchr(debut, '/');
    if (fin == NULL) {
        fin = debut + strlen(debut);
    }
    {
        size_t prefixe = (size_t)(debut - url);

        return page_dupliquer_n(url, prefixe + (size_t)(fin - debut));
    }
}

static void historique_ajouter(Onglet *o, const char *url)
{
    if (o->position_historique + 1 < o->nombre_historique) {
        for (size_t i = o->position_historique + 1; i < o->nombre_historique; i++) {
            free(o->historique[i]);
        }
        o->nombre_historique = o->position_historique + 1;
    }
    o->historique = realloc(o->historique,
                            (o->nombre_historique + 1) * sizeof *o->historique);
    if (o->historique == NULL) {
        return;
    }
    o->historique[o->nombre_historique++] = page_dupliquer(url);
    o->position_historique = o->nombre_historique - 1;
}

static bool html_detecte(const char *source)
{
    return source != NULL &&
           (strstr(source, "<!doctype html") != NULL ||
            strstr(source, "<!DOCTYPE html") != NULL ||
            strstr(source, "<html") != NULL);
}

static void onglet_charger(Onglet *o, const char *adresse, bool historique)
{
    Navigateur *n = o->navigateur;
    char *source = NULL;
    bool local = true;
    char *erreur = NULL;

    free(o->erreur);
    o->erreur = NULL;
    o->charge = false;
    if (o->runtime != NULL) {
        page_runtime_liberer(o->runtime);
        o->runtime = NULL;
    }
    free(o->origine);
    o->origine = NULL;

    if (adresse == NULL || adresse[0] == '\0' ||
        strcmp(adresse, "luciole://accueil") == 0) {
        source = page_dupliquer(SOURCE_ACCUEIL);
        free(o->url);
        o->url = page_dupliquer("luciole://accueil");
        local = true;
    } else if (commence_par(adresse, "http://") ||
               commence_par(adresse, "https://")) {
        local = false;
        o->origine = origine_depuis_url(adresse);
        source = lire_page_http(adresse, &erreur);
        journaliser(n, &n->reseau, &n->nombre_reseau, adresse);
        free(o->url);
        o->url = page_dupliquer(adresse);
    } else {
        char *chemin = resoudre_chemin_local(adresse);
        size_t taille = 0;

        local = true;
        source = page_lire_fichier(chemin != NULL ? chemin : adresse, &taille);
        if (source == NULL) {
            erreur = concatener("Fichier introuvable : ",
                                chemin != NULL ? chemin : adresse);
        }
        {
            char *canonique = concatener("luciole://local/",
                                         chemin != NULL ? chemin : adresse);
            free(o->url);
            o->url = canonique;
        }
        free(chemin);
    }

    if (source != NULL && !local && html_detecte(source)) {
        free(source);
        source = NULL;
        erreur = page_dupliquer(
            "La ressource distante est du HTML. Le Navigateur Luciole "
            "n’exécute que des pages Luciole natives (.lucp, .page, .lui).");
    }
    if (source == NULL) {
        o->erreur = erreur != NULL ? erreur : page_dupliquer("Chargement impossible.");
        o->titre = page_dupliquer("Erreur");
        redessiner(n);
        return;
    }

    o->local = local;
    memset(&o->hote, 0, sizeof o->hote);
    installer_hote(o);

    o->runtime = page_runtime_creer(&o->hote);
    page_runtime_activer(o->runtime);
    if (!page_runtime_charger_source(o->runtime, source, o->url)) {
        o->erreur = page_dupliquer(page_runtime_message_erreur(o->runtime) != NULL
                                       ? page_runtime_message_erreur(o->runtime)
                                       : "Analyse de la page impossible.");
        page_runtime_liberer(o->runtime);
        o->runtime = NULL;
        o->titre = page_dupliquer("Erreur");
        free(source);
        if (historique) {
            historique_ajouter(o, adresse);
        }
        redessiner(n);
        return;
    }
    free(source);
    free(o->titre);
    o->titre = page_dupliquer(page_runtime_titre(o->runtime));
    o->charge = true;
    maj_titre_fenetre(n);
    if (historique) {
        historique_ajouter(o, o->url);
    }
    mettre_a_jour_taille(n);
    redessiner(n);
    /* « naviguer » appelé depuis au_démarrage est appliqué ici. */
    appliquer_navigation(n);
}

static Onglet *onglet_creer(Navigateur *n)
{
    Onglet *o = calloc(1, sizeof *o);

    if (o == NULL) {
        return NULL;
    }
    o->navigateur = n;
    return o;
}

static void onglet_liberer(Onglet *o)
{
    if (o == NULL) {
        return;
    }
    if (o->runtime != NULL) {
        page_runtime_liberer(o->runtime);
    }
    free(o->url);
    free(o->titre);
    free(o->source);
    free(o->origine);
    free(o->erreur);
    for (size_t i = 0; i < o->nombre_historique; i++) {
        free(o->historique[i]);
    }
    free(o->historique);
    free(o->navigation_differee);
    free(o);
}

static Onglet *onglet_actif(Navigateur *n)
{
    if (n->nombre_onglets == 0 || n->actif >= n->nombre_onglets) {
        return NULL;
    }
    return n->onglets[n->actif];
}

/* Le titre de la fenêtre suit la page affichée : c’est le nom visible du
 * système en cours de consultation, rien d’autre. */
static void maj_titre_fenetre(Navigateur *n)
{
    Onglet *o = onglet_actif(n);
    const char *titre = o != NULL && o->titre != NULL && o->titre[0] != '\0'
                             ? o->titre
                             : "Navigateur";

    if (n->fenetre != NULL) {
        fenetre_definir_titre(n->fenetre, titre);
    }
}

/* ------------------------------------------------------------------
 * Hôte des pages
 * ------------------------------------------------------------------ */
static char *hote_requete(void *contexte, const char *methode, const char *url,
                          const char *corps, const char *entetes)
{
    Onglet *o = contexte;
    Navigateur *n = o->navigateur;
    char *complete = NULL;
    char *resultat;
    char *cookie = cookies_entete();
    char *entetes_complets = NULL;
    char ligne[512];

    if (url == NULL) {
        free(cookie);
        return page_dupliquer("{\"statut\":0,\"erreur\":\"URL vide\"}");
    }
    if (url[0] == '/' && o->origine != NULL) {
        complete = concatener(o->origine, url);
    } else {
        complete = page_dupliquer(url);
    }
    if (cookie != NULL) {
        size_t taille = strlen(entetes != NULL ? entetes : "") +
                        strlen(cookie) + 2;

        entetes_complets = malloc(taille);
        if (entetes_complets != NULL) {
            snprintf(entetes_complets, taille, "%s%s%s",
                     entetes != NULL ? entetes : "",
                     entetes != NULL && entetes[0] != '\0' ? "\n" : "", cookie);
        }
    }
    resultat = reseau_requete(methode, complete, corps,
                              entetes_complets != NULL ? entetes_complets
                                                       : entetes,
                              20);
    cookies_absorber(resultat);
    free(entetes_complets);
    free(cookie);
    snprintf(ligne, sizeof ligne, "%s %s", methode != NULL ? methode : "GET",
             complete != NULL ? complete : url);
    journaliser(n, &n->reseau, &n->nombre_reseau, ligne);
    free(complete);
    return resultat;
}

static char *hote_lire_stockage(void *contexte, const char *cle)
{
    Onglet *o = contexte;
    char *chemin = chemin_config("/stockage.tsv");
    FILE *f;
    char ligne[4096];
    char *resultat = NULL;

    if (chemin == NULL || cle == NULL) {
        free(chemin);
        return NULL;
    }
    f = fopen(chemin, "r");
    if (f == NULL) {
        free(chemin);
        return NULL;
    }
    while (fgets(ligne, sizeof ligne, f) != NULL) {
        char *tab1 = strchr(ligne, '\t');
        char *tab2 = tab1 != NULL ? strchr(tab1 + 1, '\t') : NULL;

        if (tab1 == NULL || tab2 == NULL) {
            continue;
        }
        *tab1 = '\0';
        *tab2 = '\0';
        {
            char *fin = strchr(tab2 + 1, '\n');

            if (fin != NULL) *fin = '\0';
        }
        if (strcmp(ligne, o->origine != NULL ? o->origine : "local") == 0 &&
            strcmp(tab1 + 1, cle) == 0) {
            resultat = page_dupliquer(tab2 + 1);
            break;
        }
    }
    fclose(f);
    free(chemin);
    return resultat;
}

static bool hote_ecrire_stockage(void *contexte, const char *cle, const char *valeur)
{
    Onglet *o = contexte;
    char *chemin = chemin_config("/stockage.tsv");
    FILE *f;
    bool ecrit = false;

    if (chemin == NULL || cle == NULL || valeur == NULL) {
        free(chemin);
        return false;
    }
    f = fopen(chemin, "a");
    if (f != NULL) {
        fprintf(f, "%s\t%s\t%s\n", o->origine != NULL ? o->origine : "local",
                cle, valeur);
        fclose(f);
        ecrit = true;
    }
    free(chemin);
    return ecrit;
}

static void hote_naviguer(void *contexte, const char *chemin)
{
    Onglet *o = contexte;
    char *cible = NULL;

    if (chemin == NULL) {
        return;
    }
    if (o->origine != NULL && chemin[0] == '/') {
        cible = concatener(o->origine, chemin);
    } else if (strstr(chemin, "://") != NULL) {
        cible = page_dupliquer(chemin);
    } else {
        cible = page_dupliquer(chemin);
    }
    free(o->navigation_differee);
    o->navigation_differee = cible != NULL ? cible : page_dupliquer(chemin);
}

/* Applique la navigation demandée pendant l’exécution d’une page, une fois
 * que le runtime a fini de tourner. */
static void appliquer_navigation(Navigateur *n)
{
    Onglet *o = onglet_actif(n);
    char *cible;

    if (o == NULL || o->navigation_differee == NULL) {
        return;
    }
    cible = o->navigation_differee;
    o->navigation_differee = NULL;
    onglet_charger(o, cible, true);
    free(cible);
}

static void hote_journal(void *contexte, const char *message)
{
    Onglet *o = contexte;

    journaliser(o->navigateur, &o->navigateur->journal,
                &o->navigateur->nombre_journal, message);
}

static char *hote_choisir_fichier(void *contexte, const char *filtre)
{
    (void)contexte;
    return systeme_choisir_fichier(filtre);
}

static void hote_route(void *contexte, const char *route)
{
    Onglet *o = contexte;
    Navigateur *n = o->navigateur;

    if (route == NULL) {
        return;
    }
    /* ajoute le fragment de route à l’adresse sans recharger la page */
    {
        char *dièse = o->url != NULL ? strchr(o->url, '#') : NULL;
        char *base = dièse != NULL ? page_dupliquer_n(o->url, (size_t)(dièse - o->url))
                                   : page_dupliquer(o->url != NULL ? o->url : "");
        char *nouvelle = concatener(base, "#");
        char *finale = concatener(nouvelle, route);

        free(base);
        free(nouvelle);
        free(o->url);
        o->url = finale;
        free(o->titre);
        o->titre = page_dupliquer(page_runtime_titre(o->runtime));
        historique_ajouter(o, o->url);
    }
    redessiner(n);
}

static void *hote_ws_ouvrir(void *contexte, const char *url, char **erreur)
{
    (void)contexte;
    return ws_connecter(url, erreur);
}

static bool hote_ws_envoyer(void *contexte, void *client, const char *texte)
{
    (void)contexte;
    return ws_envoyer((WsClient *)client, texte);
}

static char *hote_ws_recevoir(void *contexte, void *client)
{
    (void)contexte;
    return ws_recevoir((WsClient *)client);
}

static void hote_ws_fermer(void *contexte, void *client)
{
    (void)contexte;
    ws_fermer((WsClient *)client);
}

static void installer_hote(Onglet *o)
{
    o->hote.contexte = o;
    o->hote.requete = hote_requete;
    o->hote.lire_stockage = hote_lire_stockage;
    o->hote.ecrire_stockage = hote_ecrire_stockage;
    o->hote.naviguer = hote_naviguer;
    o->hote.journal = hote_journal;
    o->hote.choisir_fichier = hote_choisir_fichier;
    o->hote.route_changee = hote_route;
    o->hote.autoriser_fichiers = o->local;
    o->hote.autoriser_reseau = true;
    o->hote.origine = o->origine;
    o->hote.ws_ouvrir = hote_ws_ouvrir;
    o->hote.ws_envoyer = hote_ws_envoyer;
    o->hote.ws_recevoir = hote_ws_recevoir;
    o->hote.ws_fermer = hote_ws_fermer;
}

/* ------------------------------------------------------------------
 * Taille, composition et rendu
 * ------------------------------------------------------------------ */
static void mettre_a_jour_taille(Navigateur *n)
{
    Onglet *o = onglet_actif(n);

    if (o != NULL && o->runtime != NULL) {
        double largeur = n->largeur;

        if (n->inspecteur) {
            largeur -= LARGEUR_INSPECTEUR;
        }
        page_runtime_definir_taille(o->runtime, largeur, n->hauteur - H_CHROME);
    }
}

static void redessiner(Navigateur *n)
{
    Onglet *o = onglet_actif(n);
    double largeur = n->largeur;
    double hauteur = n->hauteur;
    double largeur_page = largeur;

    if (n->inspecteur) {
        largeur_page -= LARGEUR_INSPECTEUR;
    }
    if (n->rendu != NULL) {
        page_cg_liberer(n->rendu);
    }
    n->rendu = page_cg_creer(largeur, hauteur, fenetre_echelle(n->fenetre));
    if (n->rendu == NULL) {
        return;
    }
    dessiner_chrome(n);

    page_liste_dessin_liberer(&n->page);
    page_liste_dessin_init(&n->page);
    {
        PageCommande *fond = page_liste_dessin_ajouter(&n->page, PAGE_DESSIN_RECT);

        if (fond != NULL) {
            fond->x = 0;
            fond->y = 0;
            fond->largeur = largeur;
            fond->hauteur = hauteur - H_CHROME;
            fond->couleur = couleur(0.043, 0.06, 0.09, 1);
        }
    }
    if (o != NULL && o->runtime != NULL) {
        page_runtime_definir_taille(o->runtime, largeur_page, hauteur - H_CHROME);
        page_disposer_arbre(o->runtime, page_cg_backend(n->rendu));
        page_peindre_arbre(o->runtime, &n->page, page_cg_backend(n->rendu));
        } else if (o != NULL && o->erreur != NULL) {
        dessiner_erreur(n, o);
    }

    page_cg_executer(n->rendu, &n->chrome, 0, 0, largeur, hauteur);
    page_cg_executer_decale(n->rendu, &n->page, 0, H_CHROME, 0, H_CHROME,
                            largeur_page, hauteur - H_CHROME);
    if (n->panneau_marque_pages) {
        dessiner_panneau_marque_pages(n);
        page_cg_executer(n->rendu, &n->panneau, 0, 0, largeur, hauteur);
    } else if (n->panneau_parametres) {
        dessiner_parametres(n);
        page_cg_executer(n->rendu, &n->panneau, 0, 0, largeur, hauteur);
    } else if (n->inspecteur) {
        dessiner_inspecteur(n, o);
        page_cg_executer(n->rendu, &n->panneau, 0, 0, largeur, hauteur);
    }
    {
        void *image = page_cg_image(n->rendu);

        if (image != NULL) {
            if (n->fenetre != NULL) {
                fenetre_definir_image(n->fenetre, image);
            }
            CFRelease(image);
        }
    }
    if (n->capture_path != NULL) {
        page_cg_ecrire_png(n->rendu, n->capture_path);
    }
    if (o != NULL && o->runtime != NULL) {
        page_runtime_marquer_propre(o->runtime);
    }
}

/* ------------------------------------------------------------------
 * Onglets
 * ------------------------------------------------------------------ */
static void nouveau_onglet(Navigateur *n, const char *adresse)
{
    Onglet *o;

    if (n->nombre_onglets >= MAX_ONGLETS) {
        return;
    }
    o = onglet_creer(n);
    if (o == NULL) {
        return;
    }
    n->onglets = realloc(n->onglets, (n->nombre_onglets + 1) * sizeof *n->onglets);
    if (n->onglets == NULL) {
        onglet_liberer(o);
        return;
    }
    n->onglets[n->nombre_onglets] = o;
    n->actif = n->nombre_onglets;
    n->nombre_onglets++;
    o->titre = page_dupliquer("Nouvel onglet");
    onglet_charger(o, adresse != NULL ? adresse : "luciole://accueil", true);
    mettre_a_jour_taille(n);
}

static void fermer_onglet(Navigateur *n, size_t index)
{
    if (n->nombre_onglets == 0 || index >= n->nombre_onglets) {
        return;
    }
    onglet_liberer(n->onglets[index]);
    memmove(n->onglets + index, n->onglets + index + 1,
            (n->nombre_onglets - index - 1) * sizeof *n->onglets);
    n->nombre_onglets--;
    if (n->nombre_onglets == 0) {
        n->actif = 0;
        nouveau_onglet(n, NULL);
    } else if (n->actif >= index && n->actif > 0) {
        n->actif--;
    }
    {
        Onglet *o = onglet_actif(n);

        if (o != NULL && o->runtime != NULL) {
            page_runtime_activer(o->runtime);
        }
    }
    mettre_a_jour_taille(n);
    redessiner(n);
}

static void activer_onglet(Navigateur *n, size_t index)
{
    if (index >= n->nombre_onglets) {
        return;
    }
    n->actif = index;
    {
        Onglet *o = onglet_actif(n);

        if (o != NULL && o->runtime != NULL) {
            page_runtime_activer(o->runtime);
        }
    }
    mettre_a_jour_taille(n);
    redessiner(n);
}

/* ------------------------------------------------------------------
 * Navigation
 * ------------------------------------------------------------------ */
static char *normaliser_adresse(const char *saisie)
{
    if (saisie == NULL || saisie[0] == '\0') {
        return page_dupliquer("luciole://accueil");
    }
    if (strstr(saisie, "://") != NULL || saisie[0] == '/' ||
        saisie[0] == '.' || saisie[0] == '~') {
        return page_dupliquer(saisie);
    }
    if (strchr(saisie, '/') == NULL && strchr(saisie, '.') == NULL) {
        return page_dupliquer(saisie);
    }
    if (saisie[0] == 'w' && commence_par(saisie, "www.")) {
        return concatener("https://", saisie);
    }
    if (strchr(saisie, ' ') == NULL) {
        return concatener("https://", saisie);
    }
    return page_dupliquer(saisie);
}

static void naviguer_adresse(Navigateur *n, const char *saisie)
{
    Onglet *o = onglet_actif(n);
    char *adresse;

    if (o == NULL) {
        return;
    }
    adresse = normaliser_adresse(saisie);
    if (adresse != NULL) {
        n->edition_adresse = false;
        onglet_charger(o, adresse, true);
        free(adresse);
    }
}

static void aller_historique(Navigateur *n, int direction)
{
    Onglet *o = onglet_actif(n);

    if (o == NULL || o->nombre_historique == 0) {
        return;
    }
    if (direction < 0 && o->position_historique > 0) {
        o->position_historique--;
    } else if (direction > 0 && o->position_historique + 1 < o->nombre_historique) {
        o->position_historique++;
    } else {
        return;
    }
    {
        char *url = page_dupliquer(o->historique[o->position_historique]);

        onglet_charger(o, url, false);
        free(url);
    }
}

static void recharger(Navigateur *n)
{
    Onglet *o = onglet_actif(n);

    if (o != NULL && o->url != NULL) {
        char *url = page_dupliquer(o->url);

        onglet_charger(o, url, false);
        free(url);
    }
}

/* ------------------------------------------------------------------
 * Marque-pages
 * ------------------------------------------------------------------ */
static void charger_marque_pages(Navigateur *n)
{
    char *chemin = chemin_config("/marque-pages.tsv");
    FILE *f;
    char ligne[4096];

    if (chemin == NULL) {
        return;
    }
    f = fopen(chemin, "r");
    free(chemin);
    if (f == NULL) {
        return;
    }
    while (fgets(ligne, sizeof ligne, f) != NULL) {
        char *tab = strchr(ligne, '\t');
        char *fin;

        if (tab == NULL) {
            continue;
        }
        *tab = '\0';
        fin = strchr(tab + 1, '\n');
        if (fin != NULL) *fin = '\0';
        n->marque_pages = realloc(n->marque_pages,
                                  (n->nombre_marque_pages + 1) *
                                      sizeof *n->marque_pages);
        if (n->marque_pages == NULL) {
            break;
        }
        n->marque_pages[n->nombre_marque_pages].titre = page_dupliquer(ligne);
        n->marque_pages[n->nombre_marque_pages].url = page_dupliquer(tab + 1);
        n->nombre_marque_pages++;
    }
    fclose(f);
}

static void sauver_marque_pages(Navigateur *n)
{
    char *chemin = chemin_config("/marque-pages.tsv");
    FILE *f;

    if (chemin == NULL) {
        return;
    }
    f = fopen(chemin, "w");
    if (f != NULL) {
        for (size_t i = 0; i < n->nombre_marque_pages; i++) {
            fprintf(f, "%s\t%s\n", n->marque_pages[i].titre,
                    n->marque_pages[i].url);
        }
        fclose(f);
    }
    free(chemin);
}


static void basculer_marque_page(Navigateur *n)
{
    Onglet *o = onglet_actif(n);

    if (o == NULL || o->url == NULL) {
        return;
    }
    for (size_t i = 0; i < n->nombre_marque_pages; i++) {
        if (strcmp(n->marque_pages[i].url, o->url) == 0) {
            free(n->marque_pages[i].titre);
            free(n->marque_pages[i].url);
            memmove(n->marque_pages + i, n->marque_pages + i + 1,
                    (n->nombre_marque_pages - i - 1) * sizeof *n->marque_pages);
            n->nombre_marque_pages--;
            sauver_marque_pages(n);
            redessiner(n);
            return;
        }
    }
    n->marque_pages = realloc(n->marque_pages,
                              (n->nombre_marque_pages + 1) * sizeof *n->marque_pages);
    if (n->marque_pages != NULL) {
        n->marque_pages[n->nombre_marque_pages].titre =
            page_dupliquer(o->titre != NULL ? o->titre : o->url);
        n->marque_pages[n->nombre_marque_pages].url = page_dupliquer(o->url);
        n->nombre_marque_pages++;
        sauver_marque_pages(n);
        redessiner(n);
    }
}

/* ------------------------------------------------------------------
 * Événements de l’interface
 * ------------------------------------------------------------------ */
static bool dans(double x, double y, double rx, double ry, double rl, double rh)
{
    return x >= rx && x < rx + rl && y >= ry && y < ry + rh;
}

static void ouvrir_fichier(Navigateur *n)
{
    char *chemin = systeme_choisir_fichier("lucp");

    if (chemin != NULL) {
        Onglet *o = onglet_actif(n);

        if (o != NULL) {
            onglet_charger(o, chemin, true);
        }
        free(chemin);
    }
    redessiner(n);
}

static void enregistrer_source(Navigateur *n)
{
    Onglet *o = onglet_actif(n);
    char *chemin;

    if (o == NULL || o->runtime == NULL) {
        return;
    }
    chemin = systeme_enregistrer_fichier("page.lucp");
    if (chemin != NULL) {
        const char *source = page_runtime_source(o->runtime);
        FILE *f = fopen(chemin, "w");

        if (f != NULL && source != NULL) {
            fputs(source, f);
            fclose(f);
        }
        free(chemin);
    }
}

static void clic(Navigateur *n, double x, double y)
{
    Onglet *o = onglet_actif(n);

    if (n->panneau_parametres) {
        n->panneau_parametres = false;
        redessiner(n);
        return;
    }
    if (n->panneau_marque_pages) {
        double y0 = H_CHROME + 8 + 62;

        for (size_t i = 0; i < n->nombre_marque_pages; i++) {
            if (dans(x, y, 20, y0 + (double)i * 34, 310, 30)) {
                char *url = page_dupliquer(n->marque_pages[i].url);

                n->panneau_marque_pages = false;
                onglet_charger(o, url, true);
                free(url);
                return;
            }
        }
        n->panneau_marque_pages = false;
        redessiner(n);
        return;
    }
    if (n->inspecteur && x >= n->largeur - LARGEUR_INSPECTEUR) {
        return;
    }

    if (y < H_ONGLETS) {
        double position = 10;

        for (size_t i = 0; i < n->nombre_onglets; i++) {
            if (x >= position && x < position + LARGEUR_ONGLET) {
                if (x > position + LARGEUR_ONGLET - 30) {
                    fermer_onglet(n, i);
                } else {
                    activer_onglet(n, i);
                }
                return;
            }
            position += LARGEUR_ONGLET + 4;
        }
        if (x >= position && x < position + 30) {
            nouveau_onglet(n, NULL);
            redessiner(n);
        }
        return;
    }
    if (y < H_CHROME) {
        double l = n->largeur;

        if (x < 44) {
            aller_historique(n, -1);
        } else if (x < 76) {
            aller_historique(n, 1);
        } else if (x < 108) {
            recharger(n);
        } else if (x >= 118 && x < l - 270) {
            n->edition_adresse = true;
            free(n->adresse_edition);
            n->adresse_edition = page_dupliquer(
                o != NULL && o->url != NULL ? o->url : "");
            n->curseur_adresse = n->adresse_edition != NULL
                                     ? strlen(n->adresse_edition) : 0;
            redessiner(n);
        } else if (x >= l - 270 && x < l - 234) {
            ouvrir_fichier(n);
        } else if (x >= l - 234 && x < l - 196) {
            basculer_marque_page(n);
        } else if (x >= l - 196 && x < l - 160) {
            n->inspecteur = !n->inspecteur;
            n->panneau_marque_pages = false;
            n->panneau_parametres = false;
            mettre_a_jour_taille(n);
            redessiner(n);
        } else if (x >= l - 160 && x < l - 122) {
            n->panneau_parametres = !n->panneau_parametres;
            n->inspecteur = false;
            n->panneau_marque_pages = false;
            mettre_a_jour_taille(n);
            redessiner(n);
        } else if (x >= l - 122) {
            n->panneau_marque_pages = !n->panneau_marque_pages;
            n->panneau_parametres = false;
            redessiner(n);
        }
        return;
    }
    if (o != NULL && o->runtime != NULL) {
        PageEvenement e;

        memset(&e, 0, sizeof e);
        e.type = PAGE_EV_MOUSE_DOWN;
        e.x = x;
        e.y = y - H_CHROME;
        page_runtime_evenement(o->runtime, &e);
        e.type = PAGE_EV_MOUSE_UP;
        page_runtime_evenement(o->runtime, &e);
        e.type = PAGE_EV_CLIC;
        page_runtime_evenement(o->runtime, &e);
        redessiner(n);
        appliquer_navigation(n);
    }
}

static void evenement_page(Navigateur *n, PageEvenement *e)
{
    Onglet *o = onglet_actif(n);

    if (o == NULL || o->runtime == NULL) {
        return;
    }
    if (page_runtime_evenement(o->runtime, e)) {
        redessiner(n);
    }
    appliquer_navigation(n);
}

static void adresse_inserer(Navigateur *n, const char *texte)
{
    size_t longueur;
    size_t octets;
    PageTampon tampon;

    if (!n->edition_adresse || texte == NULL) {
        return;
    }
    longueur = n->adresse_edition != NULL ? strlen(n->adresse_edition) : 0;
    if (n->curseur_adresse > longueur) {
        n->curseur_adresse = longueur;
    }
    octets = n->curseur_adresse;
    page_tampon_init(&tampon);
    page_tampon_ajouter(&tampon, n->adresse_edition != NULL ? n->adresse_edition : "",
                        octets);
    page_tampon_ajouter_texte(&tampon, texte);
    page_tampon_ajouter_texte(&tampon,
                              n->adresse_edition != NULL ? n->adresse_edition + octets : "");
    free(n->adresse_edition);
    n->adresse_edition = tampon.donnees != NULL ? tampon.donnees : page_dupliquer("");
    n->curseur_adresse += strlen(texte);
    page_tampon_liberer(&tampon);
    redessiner(n);
}

static void adresse_retour(Navigateur *n)
{
    size_t longueur;

    if (n->adresse_edition == NULL || n->curseur_adresse == 0) {
        return;
    }
    longueur = utf8_octets(n->adresse_edition, n->curseur_adresse);
    if (longueur == 0) {
        return;
    }
    {
        size_t precedent = 0;
        size_t i = 0;

        while (i < longueur) {
            size_t avance = 0;
            page_utf8_decoder(n->adresse_edition + i, &avance);
            if (avance == 0) break;
            if (i + avance >= longueur) break;
            precedent = i;
            i += avance;
        }
        if (precedent == 0 && longueur > 0) {
            memmove(n->adresse_edition, n->adresse_edition + longueur,
                    strlen(n->adresse_edition + longueur) + 1);
        } else {
            memmove(n->adresse_edition + precedent,
                    n->adresse_edition + longueur,
                    strlen(n->adresse_edition + longueur) + 1);
        }
        n->curseur_adresse--;
    }
    redessiner(n);
}

static void touche(Navigateur *n, uint32_t code, int mods)
{
    Onglet *o = onglet_actif(n);

    if ((mods & 8) != 0) {
        if (code == 79) { /* O */
            ouvrir_fichier(n);
            return;
        }
        if (code == 83) { /* S */
            enregistrer_source(n);
            return;
        }
        if (code == 76) { /* L */
            n->edition_adresse = true;
            free(n->adresse_edition);
            n->adresse_edition = page_dupliquer(o != NULL && o->url != NULL ? o->url : "");
            n->curseur_adresse = n->adresse_edition != NULL ? strlen(n->adresse_edition) : 0;
            redessiner(n);
            return;
        }
    }
    if (n->edition_adresse) {
        if (code == 8) {
            adresse_retour(n);
        } else if (code == 27) {
            n->edition_adresse = false;
            redessiner(n);
        } else if (code == 13) {
            naviguer_adresse(n, n->adresse_edition);
        } else if (code == 37) {
            if (n->curseur_adresse > 0) n->curseur_adresse--;
            redessiner(n);
        } else if (code == 39) {
            size_t l = n->adresse_edition != NULL ? strlen(n->adresse_edition) : 0;

            if (n->curseur_adresse < l) n->curseur_adresse++;
            redessiner(n);
        }
        return;
    }
    if (n->panneau_parametres && code == 27) {
        n->panneau_parametres = false;
        redessiner(n);
        return;
    }
    {
        PageEvenement e;

        memset(&e, 0, sizeof e);
        e.type = PAGE_EV_TOUCHE;
        e.touche = code;
        e.touches = mods;
        evenement_page(n, &e);
    }
}

static void texte(Navigateur *n, const char *contenu)
{
    if (n->edition_adresse) {
        adresse_inserer(n, contenu);
        return;
    }
    {
        PageEvenement e;

        memset(&e, 0, sizeof e);
        e.type = PAGE_EV_TEXTE;
        e.texte = (char *)contenu;
        evenement_page(n, &e);
    }
}

static void survol(Navigateur *n, double x, double y)
{
    Onglet *o = onglet_actif(n);

    if (o == NULL || o->runtime == NULL || y < H_CHROME) {
        return;
    }
    {
        PageEvenement e;

        memset(&e, 0, sizeof e);
        e.type = PAGE_EV_MOUSE_MOVE;
        e.x = x;
        e.y = y - H_CHROME;
        page_runtime_evenement(o->runtime, &e);
        redessiner(n);
    }
}

static void molette(Navigateur *n, double x, double y, double dx, double dy)
{
    Onglet *o = onglet_actif(n);

    if (o == NULL || o->runtime == NULL || y < H_CHROME) {
        return;
    }
    {
        PageEvenement e;

        memset(&e, 0, sizeof e);
        e.type = PAGE_EV_MOELLETTE;
        e.x = x;
        e.y = y - H_CHROME;
        e.delta_x = dx;
        e.delta_y = dy;
        page_runtime_evenement(o->runtime, &e);
        redessiner(n);
    }
}

/* ------------------------------------------------------------------
 * Boucle
 * ------------------------------------------------------------------ */
static void clic(Navigateur *n, double x, double y);

static void sur_evenement(PageEvenement *e, void *contexte)
{
    Navigateur *n = contexte;

    switch (e->type) {
    case PAGE_EV_MOUSE_DOWN:
        break;
    case PAGE_EV_MOUSE_UP:
        clic(n, e->x, e->y);
        break;
    case PAGE_EV_MOUSE_MOVE:
        survol(n, e->x, e->y);
        break;
    case PAGE_EV_MOELLETTE:
        molette(n, e->x, e->y, e->delta_x, e->delta_y);
        break;
    case PAGE_EV_TOUCHE:
        touche(n, e->touche, e->touches);
        break;
    case PAGE_EV_TEXTE:
        texte(n, e->texte != NULL ? e->texte : "");
        break;
    case PAGE_EV_REDIMENSION:
        n->largeur = e->largeur_fenetre;
        n->hauteur = e->hauteur_fenetre;
        mettre_a_jour_taille(n);
        redessiner(n);
        break;
    default:
        break;
    }
}

static void sur_tick(void *contexte)
{
    Navigateur *n = contexte;
    Onglet *o = onglet_actif(n);
    static double dernier = 0;
    double maintenant = (double)clock() / (double)CLOCKS_PER_SEC * 1000.0;
    double delta = dernier > 0 ? maintenant - dernier : 16;
    bool rafraichir = false;

    dernier = maintenant;
    if (n->fenetre != NULL) {
        double l = fenetre_largeur_points(n->fenetre);
        double h = fenetre_hauteur_points(n->fenetre);

        if (l != n->largeur || h != n->hauteur) {
            n->largeur = l;
            n->hauteur = h;
            mettre_a_jour_taille(n);
            rafraichir = true;
        }
    }
    if (o != NULL && o->runtime != NULL) {
        if (page_runtime_avancer(o->runtime, delta > 250 ? 250 : delta)) {
            rafraichir = true;
        }
        if (page_runtime_est_sale(o->runtime)) {
            rafraichir = true;
        }
    }
    if (rafraichir) {
        redessiner(n);
        if (o != NULL && o->runtime != NULL) {
            page_runtime_marquer_propre(o->runtime);
        }
    }
}

/* On intercepte les clics au niveau de la vue : le module fenêtre envoie
 * des événements bruts, le navigateur décide quels sont pour lui. */

/* Cherche un nœud par libellé : nom d’attribut pour un champ éditable,
 * texte affiché sinon. Réutilise la même convention que l’outil CLI. */
static PageNoeud *noeud_par_libelle(PageNoeud *noeud, const char *libelle)
{
    if (noeud == NULL) {
        return NULL;
    }
    if (page_noeud_est_editable(noeud)) {
        /* Un champ .lui porte « nom » ; un champ .lucp porte « lié ».
         * Les deux sont acceptés : c’est l’identité du champ. */
        const char *identite = page_noeud_texte_attribut(noeud, "nom");
        const char *lie = page_noeud_texte_attribut(noeud, "lié");
        const char *alias = page_noeud_texte_attribut(noeud, "lie");

        if (identite != NULL && page_texte_egal(identite, libelle)) {
            return noeud;
        }
        if (lie != NULL && page_texte_egal(lie, libelle)) {
            return noeud;
        }
        if (alias != NULL && page_texte_egal(alias, libelle)) {
            return noeud;
        }
        /* à défaut, l’étiquette du champ sert d’identité */
        if (noeud->texte != NULL && page_texte_egal(noeud->texte, libelle)) {
            return noeud;
        }
        return NULL;
    }
    if (noeud->texte != NULL && page_texte_egal(noeud->texte, libelle)) {
        return noeud;
    }
    for (size_t i = 0; i < noeud->nombre_enfants; i++) {
        PageNoeud *trouve = noeud_par_libelle(noeud->enfants[i], libelle);

        if (trouve != NULL) {
            return trouve;
        }
    }
    return NULL;
}

/* ------------------------------------------------------------------
 * Entrée
 * ------------------------------------------------------------------ */
static char *page_du_paquet(const char *executable)
{
    char resolution[4096];
    char *barre;
    char *chemin;

    if (executable == NULL || realpath(executable, resolution) == NULL) {
        return NULL;
    }
    barre = strrchr(resolution, '/');
    if (barre == NULL) {
        return NULL;
    }
    *barre = '\0';
    chemin = page_dupliquer(resolution);
    if (chemin == NULL) {
        return NULL;
    }
    /* Le paquet peut contenir une page .lucp, .page ou .lui : on prend la
     * première ressource présente, dans cet ordre de préférence. */
    {
        static const char *EXTENSIONS[] = {".lucp", ".page", ".lui"};

        for (size_t i = 0; i < sizeof EXTENSIONS / sizeof EXTENSIONS[0]; i++) {
            PageTampon t;

            page_tampon_init(&t);
            page_tampon_ajouter_f(&t, "%s/../Resources/app%s", chemin,
                                  EXTENSIONS[i]);
            page_tampon_liberer(&t);
            if (t.donnees != NULL) {
                char *candidat = page_dupliquer(t.donnees);
                FILE *f = candidat != NULL ? fopen(candidat, "r") : NULL;

                if (f != NULL) {
                    fclose(f);
                    free(chemin);
                    return candidat;
                }
                free(candidat);
            }
        }
    }
    free(chemin);
    return NULL;
}

/* Première adresse passée en argument, en ignorant les paramètres injectés
 * par LaunchServices (« -psn_0_12345 ») et les options commençant par « - ». */
static const char *adresse_des_arguments(int argc, char **argv)
{
    for (int i = 1; i < argc; i++) {
        const char *a = argv[i];

        if (a == NULL || a[0] == '\0') {
            continue;
        }
        if (a[0] == '-') {
            continue;
        }
        return a;
    }
    return NULL;
}

int main(int argc, char **argv)
{
    Navigateur n;
    char *page_paquet = NULL;
    FenetreCallbacks callbacks;
    const char *adresse = adresse_des_arguments(argc, argv);

    if (adresse == NULL) {
        page_paquet = page_du_paquet(argv[0]);
        if (page_paquet != NULL) {
            adresse = page_paquet;
        }
    }

    memset(&n, 0, sizeof n);
    n.largeur = 1280;
    n.hauteur = 860;
    page_liste_dessin_init(&n.chrome);
    page_liste_dessin_init(&n.page);
    page_liste_dessin_init(&n.panneau);
    charger_marque_pages(&n);
    cookies_fichier_lire();

    callbacks.evenement = sur_evenement;
    callbacks.tick = sur_tick;
    callbacks.contexte = &n;
    /* Mode scénario : interactions réelles dans le moteur, sans fenêtre */
    if (argc > 1 && strcmp(argv[1], "--scenario") == 0 && argc >= 7) {
        FILE *f;
        char ligne[2048];

        n.largeur = atof(argv[2]);
        n.hauteur = atof(argv[3]);
        n.capture_path = argv[4];
        nouveau_onglet(&n, argv[6]);
        redessiner(&n);
        f = fopen(argv[5], "r");
        if (f != NULL) {
            while (fgets(ligne, sizeof ligne, f) != NULL) {
                char *p = ligne;
                size_t l = strlen(p);

                while (l > 0 && (p[l-1] == '\n' || p[l-1] == '\r')) p[--l] = '\0';
                while (*p == ' ' || *p == '\t') p++;
                if (*p == '\0' || *p == '#') continue;
                if (strncmp(p, "onglet ", 7) == 0) {
                    onglet_charger(onglet_actif(&n), p + 7, true);
                } else if (strncmp(p, "cliquer ", 8) == 0) {
                    /* « cliquer LIBELLÉ » : cible trouvée par texte ou nom */
                    Onglet *o = onglet_actif(&n);
                    PageNoeud *cible = o != NULL && o->runtime != NULL
                                            ? noeud_par_libelle(
                                                  page_runtime_racine(o->runtime),
                                                  p + 8)
                                            : NULL;

                    if (cible == NULL) {
                        fprintf(stderr, "[scénario] libellé introuvable : %s\n",
                                p + 8);
                        continue;
                    }
                    clic(&n, cible->x + cible->largeur / 2 + H_CHROME * 0,
                         cible->y + cible->hauteur / 2 + H_CHROME);
                    printf("[scénario] cliquer « %s »\n", p + 8);
                } else if (strncmp(p, "saisir ", 7) == 0) {
                    /* « saisir NOM | TEXTE » : champ ciblé par son nom */
                    char *barre = strchr(p + 7, '|');
                    Onglet *o = onglet_actif(&n);
                    PageNoeud *cible;

                    if (barre == NULL || o == NULL || o->runtime == NULL) {
                        fprintf(stderr, "[scénario] saisir attend « NOM | TEXTE »\n");
                        continue;
                    }
                    {
                        const char *debut = p + 7;
                        size_t n;
                        char nom[128];

                        while (*debut == ' ') debut++;
                        n = (size_t)(barre - debut);
                        while (n > 0 && debut[n - 1] == ' ') n--;
                        if (n >= sizeof nom) n = sizeof nom - 1;
                        memcpy(nom, debut, n);
                        nom[n] = '\0';
                        cible = noeud_par_libelle(page_runtime_racine(o->runtime),
                                                  nom);
                    }
                    if (cible == NULL) {
                        fprintf(stderr, "[scénario] champ introuvable : %s\n",
                                p + 7);
                        continue;
                    }
                    clic(&n, cible->x + cible->largeur / 2,
                         cible->y + cible->hauteur / 2 + H_CHROME);
                    {
                        const char *v = barre + 1;

                        /* Vider le champ avant de saisir : sinon le texte
                         * s’insère devant la valeur existante (« 1 » + « 1 »
                         * donnait « 11 »). Le champ lié est remis à vide via
                         * son état, le champ .lui efface sa saisie. */
                        if (cible->runtime != NULL) {
                            const char *lie = page_noeud_texte_attribut(cible, "lié");

                            if (lie != NULL) {
                                page_etats_appliquer(cible->runtime, lie,
                                                     valeur_texte("", 0));
                            } else {
                                page_noeud_definir_saisie(cible, "");
                                cible->curseur = 0;
                                cible->ancre = 0;
                            }
                        }
                        while (*v == ' ') v++;
                        texte(&n, v);
                    }
                    printf("[scénario] saisir %s\n", barre + 1);
                } else if (strncmp(p, "clic ", 5) == 0) {
                    double x = 0, y = 0;
                    sscanf(p + 5, "%lf %lf", &x, &y);
                    clic(&n, x, y);
                } else if (strncmp(p, "défiler ", 8) == 0 ||
                           strncmp(p, "defiler ", 8) == 0) {
                    /* « défiler DX DY » : molette sur la page courante, pour
                     * photographier le bas d’une page plus haute que la
                     * fenêtre sans agrandir la fenêtre. */
                    double dx = 0, dy = 0;
                    PageEvenement e;

                    sscanf(p + 8, "%lf %lf", &dx, &dy);
                    memset(&e, 0, sizeof e);
                    e.type = PAGE_EV_MOELLETTE;
                    e.x = 20;
                    e.y = H_CHROME + 40;
                    e.delta_x = dx;
                    e.delta_y = dy;
                    evenement_page(&n, &e);
                    printf("[scénario] défiler %.0f,%.0f\n", dx, dy);
                } else if (strncmp(p, "taper ", 6) == 0) {
                    texte(&n, p + 6);
                } else if (strncmp(p, "touche ", 7) == 0) {
                    touche(&n, (uint32_t)atoi(p + 7), 0);
                } else if (strncmp(p, "capturer ", 9) == 0) {
                    n.capture_path = p + 9;
                    redessiner(&n);
                } else if (strncmp(p, "attendre ", 9) == 0) {
                    Onglet *actif = onglet_actif(&n);
                    double ms = atof(p + 9);

                    if (actif != NULL && actif->runtime != NULL) {
                        page_runtime_avancer(actif->runtime, ms);
                    }
                    redessiner(&n);
                }
            }
            fclose(f);
        }
        redessiner(&n);
        for (size_t i = 0; i < n.nombre_onglets; i++) {
            onglet_liberer(n.onglets[i]);
        }
        free(n.onglets);
        page_liste_dessin_liberer(&n.chrome);
        page_liste_dessin_liberer(&n.page);
        page_liste_dessin_liberer(&n.panneau);
        page_cg_liberer(n.rendu);
        cookies_liberer();
        return 0;
    }

    /* Mode capture : rendu hors fenêtre pour les tests et la documentation.
     * Sans page explicite, on capture la page d’accueil ou celle du paquet. */
    if (argc > 4 && strcmp(argv[1], "--capture") == 0) {
        n.largeur = atof(argv[2]);
        n.hauteur = atof(argv[3]);
        n.capture_path = argv[4];
        nouveau_onglet(&n, argc >= 6 ? argv[5]
                                     : (page_paquet != NULL ? page_paquet
                                                            : "luciole://accueil"));
        redessiner(&n);
        for (size_t i = 0; i < n.nombre_onglets; i++) onglet_liberer(n.onglets[i]);
        free(n.onglets);
        page_liste_dessin_liberer(&n.chrome);
        page_liste_dessin_liberer(&n.page);
        page_liste_dessin_liberer(&n.panneau);
        page_cg_liberer(n.rendu);
        cookies_liberer();
        return 0;
    }

    n.fenetre = fenetre_creer("Navigateur", n.largeur, n.hauteur,
                              callbacks);
    if (n.fenetre == NULL) {
        fprintf(stderr, "Impossible de créer la fenêtre du navigateur.\n");
        return 1;
    }
    n.largeur = fenetre_largeur_points(n.fenetre);
    n.hauteur = fenetre_hauteur_points(n.fenetre);

    nouveau_onglet(&n, adresse != NULL ? adresse : "luciole://accueil");
    redessiner(&n);
    fenetre_boucle(n.fenetre);

    for (size_t i = 0; i < n.nombre_onglets; i++) {
        onglet_liberer(n.onglets[i]);
    }
    free(n.onglets);
    for (size_t i = 0; i < n.nombre_marque_pages; i++) {
        free(n.marque_pages[i].titre);
        free(n.marque_pages[i].url);
    }
    free(n.marque_pages);
    for (size_t i = 0; i < n.nombre_journal; i++) free(n.journal[i]);
    free(n.journal);
    for (size_t i = 0; i < n.nombre_reseau; i++) free(n.reseau[i]);
    free(n.reseau);
    free(n.adresse_edition);
    free(page_paquet);
    page_liste_dessin_liberer(&n.chrome);
    page_liste_dessin_liberer(&n.page);
    page_liste_dessin_liberer(&n.panneau);
    page_cg_liberer(n.rendu);
    cookies_liberer();
    fenetre_liberer(n.fenetre);
    return 0;
}
