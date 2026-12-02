/* ============================================================
 * luciole_frontend.c —— outil en ligne de commande du front-end
 *
 *   luciole-frontend vérifier page.lucp | page.page | page.lui
 *   luciole-frontend rendre page.lucp sortie.png [largeur hauteur]
 *   luciole-frontend arbre page.lucp
 * ============================================================ */

#include "page_analyseur.h"
#include "page_formats.h"
#include "page_dessin.h"
#include "page_grammaire.h"
#include "page_disposition.h"
#include "page_runtime.h"
#include "page_runtime_interne.h"
#include "page_util.h"
#include "rendu_cg.h"
#include "reseau.h"

#include <CoreFoundation/CoreFoundation.h>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static bool commence_par(const char *texte, const char *prefixe)
{
    return texte != NULL && strncmp(texte, prefixe, strlen(prefixe)) == 0;
}

static void afficher_aide(void)
{
    printf("Luciole Frontend — moteur d’interface natif\n"
           "\n"
           "UTILISATION\n"
           "  luciole-frontend vérifier FICHIER.lucp|.page|.lui\n"
           "  luciole-frontend rendre FICHIER.lucp|.page|.lui SORTIE.png [LARGEUR HAUTEUR]\n"
           "  luciole-frontend arbre FICHIER.lucp|.page|.lui\n"
           "  luciole-frontend scénario FICHIER.lucp SCRIPT SORTIE.png [L H]\n"
           "  luciole-frontend formater FICHIER.lucp [--écrire]\n"
           "  luciole-frontend init DOSSIER\n"
           "  luciole-frontend servir [DOSSIER] [--port N]\n"
           "  luciole-frontend construire FICHIER.lucp [--sortie APP]\n"
           "  luciole-frontend exécuter FICHIER.lucp|.page|.lui\n"
           "\n"
           "FORMATS\n"
           "  .lucp  langage d’interface complet (états, styles, routes)\n"
           "  .page  langage de page simplifié (blocs « fin »)\n"
           "  .lui   document de nœuds, ligne par ligne\n");
}

static int verifier(const char *chemin)
{
    size_t taille = 0;
    char *source = page_lire_fichier(chemin, &taille);
    PageDocument *document;
    int resultat = 0;

    if (source == NULL) {
        fprintf(stderr, "Fichier introuvable : %s\n", chemin);
        return 3;
    }
    document = page_analyser_auto(source, chemin);
    if (document == NULL) {
        erreur_afficher(stderr, source);
        resultat = 1;
    } else {
        PageDiagnostics diagnostics;
        PageRuntime *verificateur = page_runtime_creer(NULL);
        bool modules_ok = page_document_inclure_modules(verificateur, document,
                                                        chemin);
        bool valide;

        if (!modules_ok) {
            fprintf(stderr, "%s : %s\n", chemin,
                    page_runtime_message_erreur(verificateur) != NULL
                        ? page_runtime_message_erreur(verificateur)
                        : "module invalide");
            page_runtime_liberer(verificateur);
            page_document_liberer(document);
            free(source);
            return 1;
        }
        valide = page_verifier_document(document, &diagnostics);
        page_runtime_liberer(verificateur);

        if (!valide) {
            for (size_t i = 0; i < diagnostics.nombre; i++) {
                fprintf(stderr, "%s:%d:%d : %s\n",
                        diagnostics.elements[i].position.fichier != NULL
                            ? diagnostics.elements[i].position.fichier : chemin,
                        diagnostics.elements[i].position.ligne,
                        diagnostics.elements[i].position.colonne,
                        diagnostics.elements[i].message);
            }
            resultat = 1;
        } else {
            printf("%s : page valide (%zu états, %zu styles, %zu vues)\n", chemin,
                   document->nombre_etats, document->nombre_styles,
                   document->nombre_vues);
        }
        page_diagnostics_liberer(&diagnostics);
        page_document_liberer(document);
    }
    free(source);
    return resultat;
}

static void afficher_arbre(PageNoeud *n, int profondeur)
{
    printf("%*s%s", profondeur * 2, "", n->type);
    if (n->texte != NULL) {
        printf(" « %s »", n->texte);
    }
    printf("  [%.0f×%.0f @ %.0f,%.0f]\n", n->largeur, n->hauteur, n->x, n->y);
    for (size_t i = 0; i < n->nombre_enfants; i++) {
        afficher_arbre(n->enfants[i], profondeur + 1);
    }
}

static int rendre(const char *entree, const char *sortie, double largeur,
                  double hauteur)
{
    PageRuntime *rt = page_runtime_creer(NULL);
    PageRenduCg *rendu;
    PageListeDessin liste;
    bool ok;

    if (rt == NULL) {
        return 1;
    }
    if (!page_runtime_charger_fichier(rt, entree)) {
        fprintf(stderr, "Erreur : %s\n", page_runtime_message_erreur(rt));
        page_runtime_liberer(rt);
        return 1;
    }
    page_runtime_definir_taille(rt, largeur, hauteur);
    rendu = page_cg_creer(largeur, hauteur, 2.0);
    if (rendu == NULL) {
        fprintf(stderr, "Impossible de créer le contexte graphique.\n");
        page_runtime_liberer(rt);
        return 1;
    }
    page_disposer_arbre(rt, page_cg_backend(rendu));
    page_liste_dessin_init(&liste);
    page_peindre_arbre(rt, &liste, page_cg_backend(rendu));
    page_cg_executer(rendu, &liste, 0, 0, largeur, hauteur);
    ok = page_cg_ecrire_png(rendu, sortie);
    printf("%s : %zu commandes de dessin → %s\n", entree, liste.nombre, sortie);
    page_liste_dessin_liberer(&liste);
    page_cg_liberer(rendu);
    page_runtime_liberer(rt);
    return ok ? 0 : 1;
}

static void rendre_courant(PageRuntime *rt, PageRenduCg **rendu,
                           PageListeDessin *liste, double l, double h,
                           const char *sortie)
{
    void *image;

    if (*rendu != NULL) {
        page_cg_liberer(*rendu);
    }
    *rendu = page_cg_creer(l, h, 2.0);
    if (*rendu == NULL) {
        return;
    }
    page_runtime_definir_taille(rt, l, h);
    page_disposer_arbre(rt, page_cg_backend(*rendu));
    page_liste_dessin_liberer(liste);
    page_liste_dessin_init(liste);
    page_peindre_arbre(rt, liste, page_cg_backend(*rendu));
    page_cg_executer(*rendu, liste, 0, 0, l, h);
    image = page_cg_image(*rendu);
    if (image != NULL) {
        CFRelease(image);
    }
    page_cg_ecrire_png(*rendu, sortie);
}

/* Hôte du mode scénario : le script peut soumettre des formulaires, donc il
 * faut le réseau et une origine de référence. Sans cela, un clic sur un
 * bouton « action + champs » ne pouvait pas être testé hors navigateur. */
static char *g_scenario_origine;

static char *scenario_requete(void *contexte, const char *methode,
                             const char *url, const char *corps,
                             const char *entetes)
{
    char complet[2048];

    (void)contexte;
    /* Une action de formulaire est souvent relative (« /connexion.lui ») :
     * comme dans le navigateur, on la résout contre l’origine de la page. */
    if (url != NULL && url[0] == '/' && g_scenario_origine != NULL) {
        snprintf(complet, sizeof complet, "%s%s", g_scenario_origine, url);
        url = complet;
    }
    return reseau_requete(methode != NULL ? methode : "GET", url, corps, entetes,
                          20);
}

/* Retient l’origine (schéma + hôte + port) de l’entrée chargée. */
static void retenir_origine(const char *entree)
{
    const char *fin;
    size_t longueur;

    if (entree == NULL || (strncmp(entree, "http://", 7) != 0 &&
                            strncmp(entree, "https://", 8) != 0)) {
        return;
    }
    free(g_scenario_origine);
    fin = strstr(entree + 8, "/");
    longueur = fin != NULL ? (size_t)(fin - entree) : strlen(entree);
    g_scenario_origine = page_dupliquer_n(entree, longueur);
}

/* Une entrée de scénario est soit un fichier local, soit une adresse HTTP. */
static bool charger_entree(PageRuntime *rt, const char *entree)
{
    if (entree == NULL) {
        return false;
    }
    if (strncmp(entree, "http://", 7) == 0 ||
        strncmp(entree, "https://", 8) == 0) {
        char *erreur = NULL;
        char *source = reseau_lire_texte(entree, &erreur);

        if (source == NULL) {
            fprintf(stderr, "Erreur réseau : %s\n",
                    erreur != NULL ? erreur : entree);
            free(erreur);
            return false;
        }
        {
            bool ok = page_runtime_charger_source(rt, source, entree);

            free(source);
            free(erreur);
            return ok;
        }
    }
    return page_runtime_charger_fichier(rt, entree);
}

/* Cherche un nœud dont le texte ou l’attribut « nom » vaut `libelle`.
 * Les scripts peuvent ainsi désigner un bouton par son libellé au lieu de
 * coordonnées, qui dépendent de la taille de rendu. */
/* Un champ éditable est désigné par son attribut « nom » (compte,
 * mot_de_passe…), pas par son étiquette : plusieurs champs peuvent partager
 * un libellé proche, et « 账号 » se retrouve aussi dans les textes d’aide.
 * Les éléments non éditables (bouton, titre…) restent désignés par leur
 * texte, qui est leur libellé naturel. */
static PageNoeud *noeud_par_libelle(PageNoeud *noeud, const char *libelle)
{
    if (noeud == NULL) {
        return NULL;
    }
    if (page_noeud_est_editable(noeud)) {
        const char *nom = page_noeud_texte_attribut(noeud, "nom");

        return nom != NULL && page_texte_egal(nom, libelle) ? noeud : NULL;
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

static int scenario(const char *entree, const char *script, const char *sortie,
                    double largeur, double hauteur)
{
    PageHote hote;
    PageRuntime *rt;

    memset(&hote, 0, sizeof hote);
    hote.requete = scenario_requete;
    hote.autoriser_reseau = true;
    hote.autoriser_fichiers = true;
    retenir_origine(entree);
    hote.origine = g_scenario_origine;
    rt = page_runtime_creer(&hote);
    FILE *f;
    char ligne[2048];
    PageRenduCg *rendu = NULL;
    PageListeDessin liste;

    if (!charger_entree(rt, entree)) {
        fprintf(stderr, "Erreur : %s\n", page_runtime_message_erreur(rt));
        page_runtime_liberer(rt);
        return 1;
    }
    page_liste_dessin_init(&liste);
    /* une première disposition est nécessaire avant tout événement :
     * les tests de survol s’appuient sur la géométrie calculée. */
    rendre_courant(rt, &rendu, &liste, largeur, hauteur, sortie);
    f = fopen(script, "r");
    if (f == NULL) {
        fprintf(stderr, "Script introuvable : %s\n", script);
        page_runtime_liberer(rt);
        return 3;
    }
    while (fgets(ligne, sizeof ligne, f) != NULL) {
        char *p = ligne;
        size_t n = strlen(p);

        while (n > 0 && (p[n-1] == '\n' || p[n-1] == '\r')) p[--n] = '\0';
        while (*p == ' ' || *p == '\t') p++;
        if (*p == '\0' || *p == '#') continue;
        if (rendu != NULL) {
            page_disposer_arbre(rt, page_cg_backend(rendu));
        }
        if (strncmp(p, "onglet ", 7) == 0) {
            /* change de page au milieu d’un scénario (utile pour un
             * formulaire joint depuis une page de connexion) */
            retenir_origine(p + 7);
            if (!charger_entree(rt, p + 7)) {
                fprintf(stderr, "Erreur : %s\n",
                        page_runtime_message_erreur(rt));
                break;
            }
            if (rendu != NULL) {
                page_disposer_arbre(rt, page_cg_backend(rendu));
            }
            rt->hote.origine = g_scenario_origine;
            printf("[scénario] onglet %s\n", p + 7);
        } else if (strncmp(p, "clic ", 5) == 0) {
            double x = 0, y = 0;
            PageEvenement e;

            sscanf(p + 5, "%lf %lf", &x, &y);
            memset(&e, 0, sizeof e);
            e.type = PAGE_EV_MOUSE_DOWN; e.x = x; e.y = y;
            page_runtime_evenement(rt, &e);
            e.type = PAGE_EV_MOUSE_UP;
            page_runtime_evenement(rt, &e);
            page_runtime_evenement(rt, &e);
            e.type = PAGE_EV_CLIC;
            page_runtime_evenement(rt, &e);
            printf("[scénario] clic %.0f,%.0f\n", x, y);
        } else if (strncmp(p, "cliquer ", 8) == 0) {
            /* expose le libellé ; les espaces internes sont conservés */
            PageNoeud *cible;
            PageEvenement e;

            {
                const char *debut = p + 8;

                while (*debut == ' ') debut++;
                if (rendu != NULL) {
                    page_disposer_arbre(rt, page_cg_backend(rendu));
                }
                cible = noeud_par_libelle(page_runtime_racine(rt), debut);
            }
            if (cible == NULL) {
                fprintf(stderr, "[scénario] libellé introuvable : %s\n", p + 8);
                continue;
            }
            {
                double cx = cible->x + cible->largeur / 2;
                double cy = cible->y + cible->hauteur / 2;

                memset(&e, 0, sizeof e);
                e.x = cx;
                e.y = cy;
                e.type = PAGE_EV_MOUSE_DOWN;
                page_runtime_evenement(rt, &e);
                e.type = PAGE_EV_MOUSE_UP;
                page_runtime_evenement(rt, &e);
                e.type = PAGE_EV_CLIC;
                page_runtime_evenement(rt, &e);
                printf("[scénario] cliquer « %s » en %.0f,%.0f\n", p + 8, cx, cy);
            }
        } else if (strncmp(p, "saisir ", 7) == 0) {
            /* « saisir LIBELLÉ | TEXTE » */
            char *barre = strchr(p + 7, '|');
            PageNoeud *cible;
            PageEvenement e;

            if (barre == NULL) {
                fprintf(stderr, "[scénario] saisir attend « LIBELLÉ | TEXTE »\n");
                continue;
            }
            {
                size_t n = (size_t)(barre - (p + 7));
                static char libelle[128];

                const char *debut = p + 7;

                while (*debut == ' ') debut++;
                n = (size_t)(barre - debut);
                while (n > 0 && (debut[n - 1] == ' ')) n--;
                if (n >= sizeof libelle) n = sizeof libelle - 1;
                memcpy(libelle, debut, n);
                libelle[n] = '\0';
                /* La disposition doit être à jour : sinon les champs
                 * suivants gardent des coordonnées nulles et le clic tombe
                 * sur le premier champ. */
                if (rendu != NULL) {
                    page_disposer_arbre(rt, page_cg_backend(rendu));
                }
                cible = noeud_par_libelle(page_runtime_racine(rt), libelle);
                if (cible == NULL) {
                    fprintf(stderr, "[scénario] libellé introuvable : %s\n",
                            libelle);
                    continue;
                }
            }
            /* Les coordonnées doivent être lues AVANT d’envoyer l’événement :
             * celui-ci reconstruit l’arbre et libère `cible`. Les relire
             * ensuite donnerait des coordonnées aléatoires, donc un clic sur
             * un autre champ (toutes les saisies atterrissaient dans le
             * premier). */
            {
                double cx = cible->x + cible->largeur / 2;
                double cy = cible->y + cible->hauteur / 2;

                memset(&e, 0, sizeof e);
                e.type = PAGE_EV_MOUSE_DOWN;
                e.x = cx;
                e.y = cy;
                page_runtime_evenement(rt, &e);
            }
            {
                const char *texte = barre + 1;

                while (*texte == ' ') texte++;
                memset(&e, 0, sizeof e);
                e.type = PAGE_EV_TEXTE;
                e.texte = (char *)texte;
                page_runtime_evenement(rt, &e);
            }
            printf("[scénario] saisir « %s » (focus=%s)\n", barre + 1,
                   rt->focus != NULL
                       ? page_noeud_texte_attribut(rt->focus, "nom")
                       : "(aucun)");
        } else if (strncmp(p, "survol ", 7) == 0) {
            double x = 0, y = 0;
            PageEvenement e;

            sscanf(p + 7, "%lf %lf", &x, &y);
            memset(&e, 0, sizeof e);
            e.type = PAGE_EV_MOUSE_MOVE; e.x = x; e.y = y;
            page_runtime_evenement(rt, &e);
        } else if (strncmp(p, "taper ", 6) == 0) {
            PageEvenement e;

            memset(&e, 0, sizeof e);
            e.type = PAGE_EV_TEXTE;
            e.texte = p + 6;
            page_runtime_evenement(rt, &e);
            printf("[scénario] texte « %s »\n", p + 6);
        } else if (strncmp(p, "touche ", 7) == 0) {
            PageEvenement e;
            int code = atoi(p + 7);

            memset(&e, 0, sizeof e);
            e.type = PAGE_EV_TOUCHE; e.touche = (uint32_t)code;
            page_runtime_evenement(rt, &e);
        } else if (strncmp(p, "redimensionner ", 15) == 0) {
            sscanf(p + 15, "%lf %lf", &largeur, &hauteur);
            page_runtime_definir_taille(rt, largeur, hauteur);
        } else if (strncmp(p, "attendre ", 9) == 0) {
            page_runtime_avancer(rt, atof(p + 9));
            printf("[scénario] attente %s ms\n", p + 9);
        } else if (strncmp(p, "capturer ", 9) == 0) {
            rendre_courant(rt, &rendu, &liste, largeur, hauteur, p + 9);
            printf("[scénario] capture %s\n", p + 9);
        }
        if (page_runtime_message_erreur(rt) != NULL) {
            fprintf(stderr, "Erreur : %s\n", page_runtime_message_erreur(rt));
        }
    }
    fclose(f);
    rendre_courant(rt, &rendu, &liste, largeur, hauteur, sortie);
    page_liste_dessin_liberer(&liste);
    page_cg_liberer(rendu);
    page_runtime_liberer(rt);
    return 0;
}


/* ==================================================================
 * Outils de développement
 * ================================================================== */
static int formater(const char *chemin, bool ecrire)
{
    size_t taille = 0;
    char *source = page_lire_fichier(chemin, &taille);
    char *curseur;
    int indentation = 0;
    PageTampon sortie;
    bool modifie = false;

    if (source == NULL) {
        fprintf(stderr, "Fichier introuvable : %s\n", chemin);
        return 3;
    }
    page_tampon_init(&sortie);
    curseur = source;
    while (*curseur != '\0') {
        char *fin = strchr(curseur, '\n');
        size_t longueur = fin != NULL ? (size_t)(fin - curseur) : strlen(curseur);
        char tampon[4096];
        char *debut;
        bool ferme = false;
        bool sinon = false;
        bool ouvre = false;

        if (longueur >= sizeof tampon) {
            longueur = sizeof tampon - 1;
        }
        memcpy(tampon, curseur, longueur);
        tampon[longueur] = '\0';
        debut = tampon;
        while (*debut == ' ' || *debut == '\t') {
            debut++;
        }
        {
            size_t l = strlen(debut);
            while (l > 0 && (debut[l-1] == ' ' || debut[l-1] == '\t')) {
                debut[--l] = '\0';
            }
        }
        if (*debut == '\0') {
            page_tampon_ajouter_c(&sortie, '\n');
        } else {
            if (strcmp(debut, "fin") == 0 || commence_par(debut, "fin ")) {
                ferme = true;
            }
            if (strcmp(debut, "sinon") == 0) {
                sinon = true;
            }
            {
                const char *mots[] = {
                    "page ", "vue ", "thème ", "theme ", "style ", "composant ",
                    "fonction ", "au_démarrage", "au_demarrage",
                    "au_démontage", "au_demontage", "au_survol", "au_focus",
                    "au_actif", "au_désactivé", "au_desactive", "au_sélectionné",
                    "au_selectionne", "si ", "pour chaque ", "tant que "
                };
                for (size_t i = 0; i < sizeof mots / sizeof mots[0]; i++) {
                    if (commence_par(debut, mots[i])) {
                        ouvre = true;
                    }
                }
            }
            if (!ouvre && strchr(debut, ' ') != NULL) {
                char premier[64];
                size_t n = 0;
                while (debut[n] != '\0' && debut[n] != ' ' && n < sizeof premier - 1) {
                    premier[n] = debut[n];
                    n++;
                }
                premier[n] = '\0';
                if (page_grammaire_element(premier) == PAGE_ELEMENT_CONTENEUR) {
                    ouvre = true;
                }
            }
            if (ferme || sinon) {
                if (indentation > 0) indentation--;
            }
            for (int i = 0; i < indentation; i++) {
                page_tampon_ajouter_texte(&sortie, "  ");
            }
            page_tampon_ajouter_texte(&sortie, debut);
            page_tampon_ajouter_c(&sortie, '\n');
            if (ouvre || sinon) {
                indentation++;
            }
        }
        if (fin == NULL) {
            break;
        }
        curseur = fin + 1;
    }
    modifie = strcmp(sortie.donnees != NULL ? sortie.donnees : "", source) != 0;
    if (ecrire) {
        FILE *f = fopen(chemin, "w");
        if (f == NULL) {
            fprintf(stderr, "Impossible d’écrire %s\n", chemin);
            free(source);
            page_tampon_liberer(&sortie);
            return 3;
        }
        fputs(sortie.donnees != NULL ? sortie.donnees : "", f);
        fclose(f);
        printf("%s : %s\n", chemin, modifie ? "formaté" : "déjà propre");
    } else {
        fputs(sortie.donnees != NULL ? sortie.donnees : "", stdout);
    }
    free(source);
    page_tampon_liberer(&sortie);
    return 0;
}

static bool ecrire_fichier(const char *chemin, const char *contenu)
{
    FILE *f = fopen(chemin, "w");

    if (f == NULL) {
        return false;
    }
    fputs(contenu, f);
    fclose(f);
    return true;
}

static int initialiser_projet(const char *nom)
{
    char commande[2048];
    PageTampon page;
    const char *modele_page =
        "page \"Mon application\" thème \"sombre\"\n"
        "  thème \"sombre\"\n"
        "    fond \"#0b1220\"\n"
        "    surface \"#121c2b\"\n"
        "    accent \"#4da3ff\"\n"
        "    texte \"#e6edf3\"\n"
        "    doux \"#8798ad\"\n"
        "  fin\n"
        "  état message = \"Bienvenue dans Luciole.\"\n"
        "  fonction saluer()\n"
        "      message = \"Bonjour depuis Luciole !\"\n"
        "  fin\n"
        "  style \"page\"\n"
        "    fond \"@fond\"\n"
        "  fin\n"
        "  style \"bouton.primaire\"\n"
        "    fond \"@accent\"\n"
        "    couleur \"#06121f\"\n"
        "    rayon 8\n"
        "    marge 10\n"
        "  fin\n"
        "  colonne marge 40 espace 16\n"
        "    titre \"Mon application\" taille 30\n"
        "    texte (message) taille 14\n"
        "    bouton \"Saluer\" classe \"primaire\" au_clic (saluer())\n"
        "  fin\n"
        "fin\n";

    snprintf(commande, sizeof commande, "mkdir -p '%s'", nom);
    if (system(commande) != 0) {
        fprintf(stderr, "Impossible de créer %s\n", nom);
        return 3;
    }
    page_tampon_init(&page);
    page_tampon_ajouter_f(&page, "%s/app.lucp", nom);
    ecrire_fichier(page.donnees, modele_page);
    page_tampon_init(&page);
    page_tampon_ajouter_f(&page, "%s/LISEZMOI.md", nom);
    ecrire_fichier(page.donnees,
        "# Projet Luciole Frontend\n\n"
        "- `app.lucp` : page native (Navigateur Luciole)\n\n"
        "## Lancer\n\n"
        "```sh\n"
        "luciole-frontend servir . --port 8080\n"
        "```\n\n"
        "Ouvrir ensuite `http://127.0.0.1:8080/app.lucp` dans le Navigateur Luciole.\n");
    page_tampon_liberer(&page);
    printf("Projet créé dans %s (app.lucp, LISEZMOI.md)\n", nom);
    return 0;
}

static int servir(const char *racine, int port)
{
    int serveur;
    struct sockaddr_in adresse;
    int opt = 1;

    serveur = socket(AF_INET, SOCK_STREAM, 0);
    if (serveur < 0) {
        perror("socket");
        return 1;
    }
    setsockopt(serveur, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof opt);
    memset(&adresse, 0, sizeof adresse);
    adresse.sin_family = AF_INET;
    adresse.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    adresse.sin_port = htons((uint16_t)port);
    if (bind(serveur, (struct sockaddr *)&adresse, sizeof adresse) < 0) {
        perror("bind");
        close(serveur);
        return 1;
    }
    listen(serveur, 32);
    printf("Serveur de développement : http://127.0.0.1:%d/\n", port);
    printf("Racine : %s\n", racine);
    fflush(stdout);
    for (;;) {
        int client = accept(serveur, NULL, NULL);
        char requete[8192];
        ssize_t lus;
        char methode[16], cible[4096];
        char chemin[4096];
        char *question;
        FILE *f;
        long taille;
        char *contenu;
        char type[128] = "application/octet-stream";
        char entete[512];

        if (client < 0) {
            break;
        }
        lus = read(client, requete, sizeof requete - 1);
        if (lus <= 0) {
            close(client);
            continue;
        }
        requete[lus] = '\0';
        if (sscanf(requete, "%15s %4095s", methode, cible) != 2) {
            close(client);
            continue;
        }
        question = strchr(cible, '?');
        if (question != NULL) *question = '\0';
        if (strstr(cible, "..") != NULL) {
            const char *refus = "HTTP/1.1 403 Forbidden\r\nContent-Length: 0\r\n\r\n";
            write(client, refus, strlen(refus));
            close(client);
            continue;
        }
        if (strcmp(cible, "/") == 0) {
            /* index du dossier : premier fichier présent parmi les trois
             * formats, comme le navigateur pour un paquet .app */
            static const char *INDEX[] = {"index.lucp", "index.page", "index.lui"};

            snprintf(chemin, sizeof chemin, "%s/index.lucp", racine);
            for (size_t i = 0; i < sizeof INDEX / sizeof INDEX[0]; i++) {
                FILE *t = fopen(chemin, "rb");

                if (t != NULL) {
                    fclose(t);
                    break;
                }
                snprintf(chemin, sizeof chemin, "%s/%s", racine, INDEX[i]);
            }
        } else {
            snprintf(chemin, sizeof chemin, "%s%s", racine, cible);
        }
        if (commence_par(chemin, racine) == false) {
            const char *refus = "HTTP/1.1 403 Forbidden\r\nContent-Length: 0\r\n\r\n";
            write(client, refus, strlen(refus));
            close(client);
            continue;
        }
        f = fopen(chemin, "rb");
        if (f == NULL) {
            const char *absent = "HTTP/1.1 404 Not Found\r\nContent-Length: 0\r\n\r\n";
            write(client, absent, strlen(absent));
            close(client);
            continue;
        }
        fseek(f, 0, SEEK_END);
        taille = ftell(f);
        rewind(f);
        contenu = malloc((size_t)taille + 1);
        if (contenu == NULL) {
            fclose(f);
            close(client);
            continue;
        }
        if (fread(contenu, 1, (size_t)taille, f) != (size_t)taille) {
            free(contenu);
            fclose(f);
            close(client);
            continue;
        }
        fclose(f);
        if (strstr(chemin, ".lucp")) {
            snprintf(type, sizeof type, "application/lucp; charset=utf-8");
        } else if (strstr(chemin, ".page")) {
            snprintf(type, sizeof type, "application/page; charset=utf-8");
        } else if (strstr(chemin, ".lui")) {
            snprintf(type, sizeof type, "application/lui; charset=utf-8");
        } else if (strstr(chemin, ".json")) {
            snprintf(type, sizeof type, "application/json; charset=utf-8");
        } else if (strstr(chemin, ".luc")) {
            snprintf(type, sizeof type, "text/plain; charset=utf-8");
        } else if (strstr(chemin, ".png")) {
            snprintf(type, sizeof type, "image/png");
        } else if (strstr(chemin, ".css") || strstr(chemin, ".html")) {
            snprintf(type, sizeof type, "text/plain; charset=utf-8");
        }
        snprintf(entete, sizeof entete,
                 "HTTP/1.1 200 OK\r\nContent-Type: %s\r\nContent-Length: %ld\r\n"
                 "Cache-Control: no-store\r\nConnection: close\r\n\r\n",
                 type, taille);
        write(client, entete, strlen(entete));
        write(client, contenu, (size_t)taille);
        free(contenu);
        close(client);
        printf("[servir] %s %s\n", methode, cible);
        fflush(stdout);
    }
    close(serveur);
    return 0;
}

static bool copier_fichier(const char *source, const char *destination)
{
    struct stat etat;
    FILE *entree;
    FILE *sortie;
    char tampon[65536];
    size_t lus;
    bool ok = true;

    /* fopen() accepte un répertoire sur macOS et fread() renvoie 0 : sans ce
     * contrôle, un chemin erroné produirait un binaire vide. */
    if (source == NULL || stat(source, &etat) != 0 || !S_ISREG(etat.st_mode)) {
        return false;
    }
    entree = fopen(source, "rb");
    if (entree == NULL) {
        return false;
    }
    sortie = fopen(destination, "wb");
    if (sortie == NULL) {
        fclose(entree);
        return false;
    }
    while ((lus = fread(tampon, 1, sizeof tampon, entree)) > 0) {
        if (fwrite(tampon, 1, lus, sortie) != lus) {
            ok = false;
            break;
        }
    }
    if (ferror(entree)) {
        ok = false;
    }
    fclose(entree);
    if (fclose(sortie) != 0) {
        ok = false;
    }
    if (!ok) {
        remove(destination);
    }
    return ok;
}

/* Le navigateur compilé se trouve dans build/navigateur. On le cherche
 * d’abord à côté de l’outil (…/build/navigateur, y compris quand la commande
 * est lancée depuis un autre répertoire), puis dans le répertoire courant,
 * et enfin dans le PATH. */
static const char *binaire_navigateur(const char *exe, char *tampon,
                                      size_t taille)
{
    struct stat etat;
    char *copie;
    char *barre;

    if (exe != NULL) {
        copie = page_dupliquer(exe);
        barre = copie != NULL ? strrchr(copie, '/') : NULL;
        if (barre != NULL) {
            *barre = '\0';
            snprintf(tampon, taille, "%s/build/navigateur", copie);
            if (stat(tampon, &etat) == 0 && S_ISREG(etat.st_mode)) {
                free(copie);
                return tampon;
            }
            snprintf(tampon, taille, "%s/navigateur", copie);
            if (stat(tampon, &etat) == 0 && S_ISREG(etat.st_mode)) {
                free(copie);
                return tampon;
            }
            /* Arborescence de diffusion : l’outil est dans 解释器/ et le
             * navigateur dans 浏览器/, tous deux à la racine du projet. */
            snprintf(tampon, taille, "%s/../浏览器/navigateur", copie);
            if (stat(tampon, &etat) == 0 && S_ISREG(etat.st_mode)) {
                free(copie);
                return tampon;
            }
            snprintf(tampon, taille, "%s/../build/navigateur", copie);
            if (stat(tampon, &etat) == 0 && S_ISREG(etat.st_mode)) {
                free(copie);
                return tampon;
            }
        }
        free(copie);
    }
    if (stat("build/navigateur", &etat) == 0 && S_ISREG(etat.st_mode)) {
        snprintf(tampon, taille, "build/navigateur");
        return tampon;
    }
    snprintf(tampon, taille, "navigateur");
    return tampon;
}

/* Extension de la page empaquetée : le paquet doit préserver le format
 * (.lucp, .page ou .lui) pour que le moteur choisisse le bon analyseur. */
static const char *extension_page(const char *page)
{
    const char *point;

    if (page == NULL) {
        return ".lucp";
    }
    point = strrchr(page, '.');
    if (point == NULL) {
        return ".lucp";
    }
    if (page_texte_egal(point, ".page") || page_texte_egal(point, ".lui") ||
        page_texte_egal(point, ".lucp")) {
        return point;
    }
    return ".lucp";
}

static int construire_paquet(const char *page, const char *sortie, const char *binaire)
{
    char commande[2048];
    char chemin[2048];
    char navigateur[2048];
    PageTampon manifeste;
    const char *extension = extension_page(page);
    snprintf(commande, sizeof commande, "rm -rf '%s' && mkdir -p '%s/Contents/MacOS' '%s/Contents/Resources'",
             sortie, sortie, sortie);
    if (system(commande) != 0) {
        fprintf(stderr, "Impossible de préparer %s\n", sortie);
        return 3;
    }
    snprintf(navigateur, sizeof navigateur, "%s/Contents/MacOS/navigateur", sortie);
    if (!copier_fichier(binaire, navigateur)) {
        fprintf(stderr, "Binaire du navigateur introuvable : %s\n", binaire);
        return 3;
    }
    chmod(navigateur, 0755);
    snprintf(chemin, sizeof chemin, "%s/Contents/Resources/app%s", sortie,
             extension);
    if (!copier_fichier(page, chemin)) {
        fprintf(stderr, "Page introuvable ou illisible : %s\n", page);
        return 3;
    }
    snprintf(chemin, sizeof chemin, "%s/Contents/Info.plist", sortie);
    page_tampon_init(&manifeste);
    page_tampon_ajouter_f(&manifeste,
        "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
        "<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" "
        "\"http://www.apple.com/DTDs/PropertyList-1.0.dtd\">\n"
        "<plist version=\"1.0\"><dict>\n"
        "<key>CFBundleName</key><string>Luciole App</string>\n"
        "<key>CFBundleIdentifier</key><string>org.luciole.application</string>\n"
        "<key>CFBundleExecutable</key><string>navigateur</string>\n"
        "<key>CFBundlePackageType</key><string>APPL</string>\n"
        "<key>CFBundleShortVersionString</key><string>1.0</string>\n"
        "<key>NSHighResolutionCapable</key><true/>\n"
        "</dict></plist>\n");
    ecrire_fichier(chemin, manifeste.donnees);
    page_tampon_liberer(&manifeste);
    snprintf(commande, sizeof commande, "codesign --force --deep -s - '%s' >/dev/null 2>&1", sortie);
    (void)system(commande);
    printf("Application empaquetée : %s (page app%s)\n", sortie, extension);
    return 0;
}

static int executer_page(const char *page, const char *binaire)
{
    pid_t pid;

    if (binaire == NULL) {
        fprintf(stderr, "Navigateur introuvable à côté de luciole-frontend.\n");
        return 3;
    }
    pid = fork();
    if (pid == 0) {
        execl(binaire, binaire, page, (char *)NULL);
        _exit(127);
    }
    if (pid < 0) {
        perror("fork");
        return 1;
    }
    printf("Page ouverte : %s\n", page);
    return 0;
}

int main(int argc, char **argv)
{
    if (argc < 3) {
        afficher_aide();
        return 2;
    }
    if (strcmp(argv[1], "vérifier") == 0 || strcmp(argv[1], "verifier") == 0) {
        return verifier(argv[2]);
    }
    if (strcmp(argv[1], "rendre") == 0) {
        double largeur = argc > 4 ? atof(argv[4]) : 1100;
        double hauteur = argc > 5 ? atof(argv[5]) : 720;

        if (argc < 4) {
            fprintf(stderr, "« rendre » attend un fichier de sortie.\n");
            return 2;
        }
        return rendre(argv[2], argv[3], largeur, hauteur);
    }
    if (strcmp(argv[1], "scénario") == 0 || strcmp(argv[1], "scenario") == 0) {
        double largeur = argc > 5 ? atof(argv[5]) : 1100;
        double hauteur = argc > 6 ? atof(argv[6]) : 760;

        if (argc < 5) {
            fprintf(stderr, "« scénario » attend un script et une sortie.\n");
            return 2;
        }
        return scenario(argv[2], argv[3], argv[4], largeur, hauteur);
    }
    if (strcmp(argv[1], "arbre") == 0) {
        PageRuntime *rt = page_runtime_creer(NULL);
        PageRenduCg *rendu;

        if (!page_runtime_charger_fichier(rt, argv[2])) {
            fprintf(stderr, "Erreur : %s\n", page_runtime_message_erreur(rt));
            page_runtime_liberer(rt);
            return 1;
        }
        page_runtime_definir_taille(rt, 1100, 720);
        rendu = page_cg_creer(1100, 720, 1);
        page_disposer_arbre(rt, page_cg_backend(rendu));
        afficher_arbre(page_runtime_racine(rt), 0);
        page_cg_liberer(rendu);
        page_runtime_liberer(rt);
        return 0;
    }
    if (strcmp(argv[1], "formater") == 0 || strcmp(argv[1], "format") == 0) {
        bool ecrire = false;
        if (argc < 3) {
            fprintf(stderr, "« formater » attend un fichier.\n");
            return 2;
        }
        for (int i = 3; i < argc; i++) {
            if (strcmp(argv[i], "--écrire") == 0 || strcmp(argv[i], "--ecrire") == 0 ||
                strcmp(argv[i], "-w") == 0) {
                ecrire = true;
            }
        }
        return formater(argv[2], ecrire);
    }
    if (strcmp(argv[1], "init") == 0 || strcmp(argv[1], "initialiser") == 0) {
        if (argc < 3) {
            fprintf(stderr, "« init » attend un nom de dossier.\n");
            return 2;
        }
        return initialiser_projet(argv[2]);
    }
    if (strcmp(argv[1], "servir") == 0) {
        int port = 8080;
        const char *racine = ".";
        for (int i = 2; i < argc; i++) {
            if (strcmp(argv[i], "--port") == 0 && i + 1 < argc) {
                port = atoi(argv[++i]);
            } else if (strcmp(argv[i], "--racine") == 0 && i + 1 < argc) {
                racine = argv[++i];
            } else if (racine != NULL && argv[i][0] != '-') {
                racine = argv[i];
            }
        }
        return servir(racine, port);
    }
    if (strcmp(argv[1], "construire") == 0 || strcmp(argv[1], "empaqueter") == 0) {
        const char *page = NULL, *sortie = "Application Luciole.app", *binaire = NULL;
        char tampon[2048];
        for (int i = 2; i < argc; i++) {
            if (strcmp(argv[i], "--sortie") == 0 && i + 1 < argc) {
                sortie = argv[++i];
            } else if (page == NULL) {
                page = argv[i];
            }
        }
        if (page == NULL) {
            fprintf(stderr, "« construire » attend une page .lucp|.page|.lui.\n");
            return 2;
        }
        if (binaire == NULL) {
            binaire = binaire_navigateur(argv[0], tampon, sizeof tampon);
        }
        return construire_paquet(page, sortie, binaire);
    }
    if (strcmp(argv[1], "exécuter") == 0 || strcmp(argv[1], "executer") == 0) {
        char tampon[2048];
        if (argc < 3) {
            fprintf(stderr, "« exécuter » attend une page .lucp|.page|.lui.\n");
            return 2;
        }
        return executer_page(argv[2],
                             binaire_navigateur(argv[0], tampon, sizeof tampon));
    }
    afficher_aide();
    return 2;
}
