#include "page_dessin.h"

#include "interpreteur.h"
#include "page_grammaire.h"
#include "page_runtime_interne.h"
#include "page_util.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void page_liste_dessin_init(PageListeDessin *liste)
{
    memset(liste, 0, sizeof *liste);
}

void page_liste_dessin_liberer(PageListeDessin *liste)
{
    if (liste == NULL) {
        return;
    }
    for (size_t i = 0; i < liste->nombre; i++) {
        free(liste->commandes[i].texte);
        free(liste->commandes[i].police);
        free(liste->commandes[i].points);
        free(liste->commandes[i].chemin_image);
    }
    free(liste->commandes);
    memset(liste, 0, sizeof *liste);
}

PageCommande *page_liste_dessin_ajouter(PageListeDessin *liste,
                                        PageTypeDessin type)
{
    PageCommande *c;

    if (liste->nombre == liste->capacite) {
        size_t capacite = liste->capacite == 0 ? 128 : liste->capacite * 2;
        PageCommande *nouveaux = realloc(liste->commandes,
                                         capacite * sizeof *nouveaux);

        if (nouveaux == NULL) {
            return NULL;
        }
        liste->commandes = nouveaux;
        liste->capacite = capacite;
    }
    c = &liste->commandes[liste->nombre++];
    memset(c, 0, sizeof *c);
    c->type = type;
    c->opacite = 1;
    c->remplir = true;
    c->bord = 0;
    return c;
}

static void ajouter_rect(PageListeDessin *liste, double x, double y,
                         double largeur, double hauteur, PageCouleur couleur,
                         double rayon, const char *origine)
{
    PageCommande *c = page_liste_dessin_ajouter(
        liste, rayon > 0 ? PAGE_DESSIN_RECT_ARRONDI : PAGE_DESSIN_RECT);

    if (c == NULL) {
        return;
    }
    c->x = x; c->y = y; c->largeur = largeur; c->hauteur = hauteur;
    c->couleur = couleur;
    c->rayon = rayon;
    c->origine = origine;
}

static void ajouter_contour(PageListeDessin *liste, double x, double y,
                            double largeur, double hauteur, PageCouleur couleur,
                            double bord, double rayon, const char *origine)
{
    PageCommande *c = page_liste_dessin_ajouter(
        liste, rayon > 0 ? PAGE_DESSIN_RECT_ARRONDI : PAGE_DESSIN_RECT);

    if (c == NULL) {
        return;
    }
    c->x = x; c->y = y; c->largeur = largeur; c->hauteur = hauteur;
    c->couleur = couleur;
    c->bord = bord;
    c->rayon = rayon;
    c->remplir = false;
    c->origine = origine;
}

static void ajouter_texte(PageListeDessin *liste, const char *texte, double x,
                          double y, const PageNoeud *noeud, PageCouleur couleur,
                          PageAlignementTexte alignement, const char *origine)
{
    PageCommande *c = page_liste_dessin_ajouter(liste, PAGE_DESSIN_TEXTE);

    if (c == NULL || texte == NULL) {
        return;
    }
    c->texte = page_dupliquer(texte);
    c->police = page_dupliquer(noeud->style.police);
    c->taille = noeud->style.taille;
    c->gras = noeud->style.gras;
    c->italique = noeud->style.italique;
    c->souligne = noeud->style.souligne;
    c->couleur = couleur;
    c->x = x;
    c->y = y;
    c->largeur = noeud->cw;
    c->hauteur = noeud->hauteur_ligne > 0 ? noeud->hauteur_ligne
                                          : noeud->style.taille * 1.3;
    c->interligne = noeud->style.interligne;
    c->alignement = alignement;
    c->origine = origine;
}

static double mesurer_texte_pour(const PageBackend *backend,
                                 const PageNoeud *noeud, const char *texte,
                                 size_t longueur)
{
    if (texte == NULL) {
        return 0;
    }
    if (backend != NULL && backend->largeur_texte != NULL) {
        return backend->largeur_texte(backend->contexte, texte, longueur,
                                      noeud->style.police, noeud->style.taille,
                                      noeud->style.gras, noeud->style.italique);
    }
    return (double)page_utf8_longueur(texte) * noeud->style.taille * 0.55;
}

static void dessiner_fond(PageNoeud *noeud, PageListeDessin *liste)
{
    PageStyleCalcule *s = &noeud->style;

    if (!s->visible) {
        return;
    }
    if (s->a_ombre_couleur) {
        PageCouleur ombre = s->ombre_couleur;
        double etendue = s->ombre_flou;
        int couches = 4;

        for (int i = couches; i >= 1; i--) {
            PageCouleur c = ombre;
            double part = (double)i / (double)couches;

            c.a = ombre.a * (1.0 - part) * 0.45 + ombre.a * 0.08;
            if (c.a <= 0.001) {
                continue;
            }
            ajouter_rect(liste, noeud->x + s->ombre_x - etendue * part,
                         noeud->y + s->ombre_y - etendue * part,
                         noeud->largeur + etendue * 2 * part,
                         noeud->hauteur + etendue * 2 * part, c,
                         s->rayon + etendue * part, "ombre");
        }
    }
    if (s->a_fond || s->a_degrade) {
        if (s->a_degrade) {
            PageCommande *c = page_liste_dessin_ajouter(liste, PAGE_DESSIN_DEGRADE);

            if (c != NULL) {
                c->x = noeud->x; c->y = noeud->y;
                c->largeur = noeud->largeur; c->hauteur = noeud->hauteur;
                c->rayon = s->rayon;
                c->couleur = s->fond;
                c->couleur2 = s->degrade_vers;
                c->a_couleur2 = true;
                c->angle = s->degrade_angle;
                c->origine = "dégradé";
            }
        } else {
            ajouter_rect(liste, noeud->x, noeud->y, noeud->largeur,
                         noeud->hauteur, s->fond, s->rayon, "fond");
        }
    }
    if (s->bord > 0) {
        ajouter_contour(liste, noeud->x, noeud->y, noeud->largeur,
                        noeud->hauteur, s->bord_couleur, s->bord, s->rayon,
                        "bord");
    }
}

static char *texte_valeur_liee(PageNoeud *noeud)
{
    const char *lie = page_noeud_texte_attribut(noeud, "lié");

    /* champ déclaratif : la saisie prime sur l’étiquette */
    if (lie == NULL && page_noeud_saisie(noeud) != NULL) {
        return page_dupliquer(page_noeud_saisie(noeud));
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
    return NULL;
}

static char *masquer_mot_de_passe(const char *texte)
{
    size_t n = page_utf8_longueur(texte);
    PageTampon t;

    page_tampon_init(&t);
    for (size_t i = 0; i < n; i++) {
        page_tampon_ajouter_texte(&t, "•");
    }
    if (t.donnees == NULL) {
        return page_dupliquer("");
    }
    return t.donnees;
}

static void dessiner_texte_simple(PageNoeud *noeud, PageListeDessin *liste,
                                  const char *texte, PageCouleur couleur)
{
    double y = noeud->cy;

    for (size_t i = 0; i < noeud->nombre_lignes; i++) {
        double x = noeud->cx;
        PageAlignementTexte alignement = PAGE_TEXTE_GAUCHE;

        if (noeud->style.alignement == PAGE_ALIGNER_CENTRE) {
            x = noeud->cx + (noeud->cw - noeud->largeurs_lignes[i]) / 2;
            alignement = PAGE_TEXTE_CENTRE;
        } else if (noeud->style.alignement == PAGE_ALIGNER_FIN) {
            x = noeud->cx + noeud->cw - noeud->largeurs_lignes[i];
            alignement = PAGE_TEXTE_DROITE;
        }
        ajouter_texte(liste, noeud->lignes[i], x, y, noeud, couleur, alignement,
                      "texte");
        y += noeud->hauteur_ligne;
    }
    (void)texte;
}

static void dessiner_editable(PageNoeud *noeud, PageListeDessin *liste,
                              const PageBackend *backend)
{
    char *valeur = texte_valeur_liee(noeud);
    const char *placeholder = page_noeud_texte_attribut(noeud, "placeholder");
    bool vide = valeur == NULL || valeur[0] == '\0';
    char *affiche = NULL;
    PageCouleur couleur = noeud->style.couleur;
    double h = noeud->style.taille * 1.3;
    double y = noeud->cy + (noeud->ch - h) / 2;
    bool avec_etiquette = noeud->texte != NULL && noeud->texte[0] != '\0';

    if (avec_etiquette) {
        PageCommande *etiquette = page_liste_dessin_ajouter(liste, PAGE_DESSIN_TEXTE);

        if (etiquette != NULL) {
            PageCouleur c = noeud->style.couleur;
            c.a *= 0.62;
            etiquette->texte = page_dupliquer(noeud->texte);
            etiquette->police = page_dupliquer(noeud->style.police);
            etiquette->taille = noeud->style.taille * 0.86;
            etiquette->gras = false;
            etiquette->couleur = c;
            etiquette->x = noeud->cx;
            etiquette->y = noeud->cy + 2;
            etiquette->largeur = noeud->cw;
            etiquette->hauteur = noeud->style.taille * 1.1;
            etiquette->origine = "étiquette-champ";
        }
        y = noeud->cy + noeud->style.taille * 1.25 + 6;
        h = noeud->style.taille * 1.35;
    }

    if (vide) {
        /* Sans « placeholder », un champ vide reste vide : l’étiquette est
         * déjà dessinée au-dessus, la répéter ici faisait doublon. */
        affiche = page_dupliquer(placeholder != NULL ? placeholder : "");
        couleur.a *= 0.55;
    } else if (page_texte_egal(noeud->type, "champ_secret")) {
        affiche = masquer_mot_de_passe(valeur);
    } else {
        affiche = page_dupliquer(valeur);
    }
    {
        PageCommande *c = page_liste_dessin_ajouter(liste, PAGE_DESSIN_TEXTE);

        if (c != NULL) {
            c->texte = affiche;
            c->police = page_dupliquer(noeud->style.police);
            c->taille = noeud->style.taille;
            c->gras = noeud->style.gras;
            c->italique = noeud->style.italique;
            c->couleur = couleur;
            c->x = noeud->cx;
            c->y = y;
            c->largeur = noeud->cw;
            c->hauteur = h;
            c->alignement = PAGE_TEXTE_GAUCHE;
            c->origine = "valeur";
            affiche = NULL;
        }
    }
    free(affiche);
    if (noeud->focus) {
        double curseur = noeud->curseur;
        double prefixe_l = 0;
        size_t octets = 0;
        char *prefixe;

        if (valeur != NULL) {
            size_t n = page_utf8_longueur(valeur);
            if (curseur > (double)n) {
                curseur = (double)n;
            }
            octets = page_utf8_octets(valeur, (size_t)curseur);
        }
        prefixe = valeur != NULL ? page_dupliquer_n(valeur, octets) : page_dupliquer("");
        prefixe_l = mesurer_texte_pour(backend, noeud, prefixe,
                                       strlen(prefixe));
        free(prefixe);
        if (page_texte_egal(noeud->type, "champ_secret")) {
            prefixe_l = curseur * noeud->style.taille * 0.55;
        }
        {
            PageCommande *c = page_liste_dessin_ajouter(liste, PAGE_DESSIN_RECT);

            if (c != NULL) {
                c->x = noeud->cx + prefixe_l;
                c->y = y + 1;
                c->largeur = 1.5;
                c->hauteur = h - 2;
                c->couleur = noeud->style.couleur;
                c->origine = "curseur";
            }
        }
    }
    free(valeur);
    if (noeud->focus) {
        ajouter_contour(liste, noeud->x - 1, noeud->y - 1, noeud->largeur + 2,
                        noeud->hauteur + 2,
                        page_couleur_rgba(0.30, 0.63, 1.0, 0.9), 2,
                        noeud->style.rayon + 1, "focus");
    }
}

static void dessiner_case(PageNoeud *noeud, PageListeDessin *liste, bool radio)
{
    double taille = 18;
    double x = noeud->cx;
    double y = noeud->cy + (noeud->ch - taille) / 2;
    PageCouleur bord = noeud->style.bord_couleur;
    bool coche = false;
    const char *lie = page_noeud_texte_attribut(noeud, "lié");
    const Valeur *valeur = page_noeud_attribut(noeud, "valeur");

    if (lie != NULL) {
        Valeur v = valeur_rien();

        if (interpreter_portee_lire(noeud->runtime->env, lie, &v)) {
            if (radio && valeur != NULL) {
                coche = valeur_egale(&v, valeur);
            } else {
                coche = page_valeur_est_vraie(&v);
            }
            valeur_liberer(&v);
        }
    }
    if (radio) {
        PageCommande *c = page_liste_dessin_ajouter(liste, PAGE_DESSIN_CERCLE);

        if (c != NULL) {
            c->x = x; c->y = y; c->largeur = taille; c->hauteur = taille;
            c->couleur = bord; c->bord = 1.2; c->remplir = false;
            c->origine = "radio";
        }
        if (coche) {
            PageCommande *p = page_liste_dessin_ajouter(liste, PAGE_DESSIN_CERCLE);

            if (p != NULL) {
                p->x = x + 5; p->y = y + 5; p->largeur = taille - 10;
                p->hauteur = taille - 10;
                p->couleur = page_couleur_rgba(0.30, 0.63, 1.0, 1);
                p->origine = "radio-coché";
            }
        }
    } else {
        ajouter_contour(liste, x, y, taille, taille, bord, 1.2, 4, "case");
        if (coche) {
            PageCommande *p = page_liste_dessin_ajouter(liste, PAGE_DESSIN_CHEMIN);

            if (p != NULL) {
                p->points = calloc(3, sizeof *p->points);
                if (p->points != NULL) {
                    p->points[0] = (PagePoint){x + 4, y + 9};
                    p->points[1] = (PagePoint){x + 8, y + 13};
                    p->points[2] = (PagePoint){x + 14, y + 4};
                    p->nombre_points = 3;
                }
                p->couleur = page_couleur_rgba(0.30, 0.63, 1.0, 1);
                p->bord = 2;
                p->remplir = false;
                p->origine = "coche";
            }
        }
    }
    if (noeud->texte != NULL) {
        ajouter_texte(liste, noeud->texte, x + taille + 8,
                      noeud->cy + (noeud->ch - noeud->hauteur_ligne) / 2, noeud,
                      noeud->style.couleur, PAGE_TEXTE_GAUCHE, "étiquette-case");
    }
}

static void dessiner_interrupteur(PageNoeud *noeud, PageListeDessin *liste)
{
    double largeur = 42, hauteur = 22;
    double x = noeud->cx;
    double y = noeud->cy + (noeud->ch - hauteur) / 2;
    bool actif = false;
    const char *lie = page_noeud_texte_attribut(noeud, "lié");

    if (lie != NULL) {
        Valeur v = valeur_rien();

        if (interpreter_portee_lire(noeud->runtime->env, lie, &v)) {
            actif = page_valeur_est_vraie(&v);
            valeur_liberer(&v);
        }
    }
    ajouter_rect(liste, x, y, largeur, hauteur,
                 actif ? page_couleur_rgba(0.20, 0.55, 0.95, 1)
                       : page_couleur_rgba(0.30, 0.34, 0.40, 1),
                 hauteur / 2, "interrupteur");
    {
        PageCommande *c = page_liste_dessin_ajouter(liste, PAGE_DESSIN_CERCLE);

        if (c != NULL) {
            c->x = actif ? x + largeur - hauteur + 3 : x + 3;
            c->y = y + 3;
            c->largeur = hauteur - 6;
            c->hauteur = hauteur - 6;
            c->couleur = page_couleur_rgba(1, 1, 1, 1);
            c->origine = "bouton-interrupteur";
        }
    }
    if (noeud->texte != NULL) {
        ajouter_texte(liste, noeud->texte, x + largeur + 8,
                      noeud->cy + (noeud->ch - noeud->hauteur_ligne) / 2, noeud,
                      noeud->style.couleur, PAGE_TEXTE_GAUCHE, "étiquette-interrupteur");
    }
}

static void dessiner_progression(PageNoeud *noeud, PageListeDessin *liste,
                                 bool curseur)
{
    double x = noeud->cx;
    double y = noeud->cy + (noeud->ch - 8) / 2;
    double largeur = noeud->cw;
    double valeur = page_noeud_nombre_attribut(noeud, "valeur", 0);
    const char *lie = page_noeud_texte_attribut(noeud, "lié");
    double part;

    if (lie != NULL) {
        Valeur v = valeur_rien();

        if (interpreter_portee_lire(noeud->runtime->env, lie, &v) &&
            v.type == V_NOMBRE) {
            valeur = v.comme.nombre;
        }
        valeur_liberer(&v);
    }
    if (valeur > 1) {
        valeur /= 100.0;
    }
    if (valeur < 0) valeur = 0;
    if (valeur > 1) valeur = 1;
    part = valeur;
    ajouter_rect(liste, x, y, largeur, 8, page_couleur_rgba(1, 1, 1, 0.10), 4,
                 "piste");
    ajouter_rect(liste, x, y, largeur * part, 8,
                 page_couleur_rgba(0.30, 0.63, 1.0, 1), 4, "remplissage");
    if (curseur) {
        PageCommande *c = page_liste_dessin_ajouter(liste, PAGE_DESSIN_CERCLE);

        if (c != NULL) {
            c->x = x + largeur * part - 8;
            c->y = y - 4;
            c->largeur = 16;
            c->hauteur = 16;
            c->couleur = page_couleur_rgba(0.95, 0.97, 1, 1);
            c->origine = "curseur-valeur";
        }
    }
}

static void dessiner_selection(PageNoeud *noeud, PageListeDessin *liste,
                               const PageBackend *backend)
{
    char *valeur = texte_valeur_liee(noeud);
    const char *lie = page_noeud_texte_attribut(noeud, "lié");
    char *affiche = valeur;

    (void)backend;
    if ((affiche == NULL || affiche[0] == '\0') && lie != NULL) {
        affiche = page_dupliquer("");
    }
    {
        PageCommande *c = page_liste_dessin_ajouter(liste, PAGE_DESSIN_TEXTE);

        if (c != NULL) {
            c->texte = page_dupliquer(affiche != NULL ? affiche
                                                      : (noeud->texte != NULL ? noeud->texte : ""));
            c->police = page_dupliquer(noeud->style.police);
            c->taille = noeud->style.taille;
            c->couleur = noeud->style.couleur;
            c->x = noeud->cx;
            c->y = noeud->cy + (noeud->ch - noeud->style.taille * 1.3) / 2;
            c->largeur = noeud->cw - 16;
            c->hauteur = noeud->style.taille * 1.3;
            c->origine = "sélection";
        }
    }
    {
        PageCommande *p = page_liste_dessin_ajouter(liste, PAGE_DESSIN_CHEMIN);

        if (p != NULL) {
            double x = noeud->cx + noeud->cw - 14;
            double y = noeud->cy + noeud->ch / 2;

            p->points = calloc(3, sizeof *p->points);
            if (p->points != NULL) {
                p->points[0] = (PagePoint){x, y - 2};
                p->points[1] = (PagePoint){x + 5, y + 4};
                p->points[2] = (PagePoint){x + 10, y - 2};
                p->nombre_points = 3;
            }
            p->bord = 1.5;
            p->remplir = false;
            p->couleur = page_couleur_rgba(0.75, 0.8, 0.9, 1);
            p->origine = "chevron";
        }
    }
    free(valeur);
}

static void dessiner_barre_defilement(PageNoeud *noeud, PageListeDessin *liste)
{
    double maximum = noeud->hauteur_contenu - noeud->ch;

    if (maximum <= 0 || noeud->ch <= 0) {
        return;
    }
    {
        double piste_x = noeud->x + noeud->largeur - 8;
        double hauteur_vue = noeud->ch;
        double proportion = hauteur_vue / noeud->hauteur_contenu;
        double hauteur_curseur = hauteur_vue * proportion;
        double position = noeud->cy + (noeud->defile_y / maximum) *
                                        (hauteur_vue - hauteur_curseur);

        if (hauteur_curseur < 24) hauteur_curseur = 24;
        ajouter_rect(liste, piste_x, noeud->cy, 4, hauteur_vue,
                     page_couleur_rgba(1, 1, 1, 0.06), 2, "piste-défilement");
        ajouter_rect(liste, piste_x, position, 4, hauteur_curseur,
                     page_couleur_rgba(1, 1, 1, 0.30), 2, "curseur-défilement");
    }
}

/* ------------------------------------------------------------------
 * Composants de données
 * ------------------------------------------------------------------ */
static const char *cle_colonne(const Valeur *colonne, size_t index, char **stockage)
{
    if (colonne->type == V_TEXTE) {
        return colonne->comme.texte.donnees;
    }
    if (colonne->type == V_DICTIONNAIRE) {
        Valeur *cle = dictionnaire_chercher(colonne->comme.objet, "clé");

        if (cle == NULL) {
            cle = dictionnaire_chercher(colonne->comme.objet, "cle");
        }
        if (cle != NULL && cle->type == V_TEXTE) {
            return cle->comme.texte.donnees;
        }
    }
    *stockage = NULL;
    (void)index;
    return NULL;
}

static char *valeur_cellule(const Valeur *ligne, const char *cle)
{
    if (ligne->type == V_DICTIONNAIRE && cle != NULL) {
        Valeur *v = dictionnaire_chercher(ligne->comme.objet, cle);

        if (v != NULL) {
            return page_valeur_vers_affichage(v);
        }
    } else if (ligne->type == V_LISTE) {
        return valeur_vers_texte(ligne);
    } else {
        return page_valeur_vers_affichage(ligne);
    }
    return page_dupliquer("");
}

static void dessiner_tableau(PageNoeud *noeud, PageListeDessin *liste,
                             const PageBackend *backend)
{
    const Valeur *colonnes = page_noeud_attribut(noeud, "colonnes_tableau");
    const Valeur *source = page_noeud_attribut(noeud, "source");
    double y = noeud->cy;
    double hauteur_ligne = 34;
    double x = noeud->cx;
    size_t ncolonnes = 0;

    if (colonnes == NULL) {
        colonnes = page_noeud_attribut(noeud, "colonnes");
    }
    if (colonnes != NULL && colonnes->type == V_LISTE) {
        ncolonnes = liste_taille(colonnes->comme.objet);
    }
    if (ncolonnes == 0) {
        return;
    }
    {
        double largeur_col = noeud->cw / (double)ncolonnes;

        for (size_t c = 0; c < ncolonnes; c++) {
            Valeur colonne = liste_obtenir(colonnes->comme.objet, c);
            char *stockage = NULL;
            const char *cle = cle_colonne(&colonne, c, &stockage);
            char *titre = NULL;

            if (colonne.type == V_DICTIONNAIRE) {
                Valeur *t = dictionnaire_chercher(colonne.comme.objet, "titre");

                if (t != NULL && t->type == V_TEXTE) {
                    titre = page_dupliquer_n(t->comme.texte.donnees,
                                             t->comme.texte.longueur);
                }
            }
            if (titre == NULL) {
                titre = colonne.type == V_TEXTE
                            ? page_dupliquer(colonne.comme.texte.donnees)
                            : (cle != NULL ? page_dupliquer(cle)
                                           : page_dupliquer(""));
            }
            PageCouleur couleur = page_couleur_rgba(0.65, 0.72, 0.82, 1);

            ajouter_rect(liste, x + largeur_col * (double)c, y, largeur_col, hauteur_ligne,
                         page_couleur_rgba(1, 1, 1, 0.04), 0, "entête-tableau");
            {
                PageCommande *t = page_liste_dessin_ajouter(liste, PAGE_DESSIN_TEXTE);

                if (t != NULL) {
                    t->texte = titre;
                    t->police = page_dupliquer(noeud->style.police);
                    t->taille = noeud->style.taille;
                    t->gras = true;
                    t->couleur = couleur;
                    t->x = x + largeur_col * (double)c + 12;
                    t->y = y + (hauteur_ligne - noeud->style.taille * 1.3) / 2;
                    t->largeur = largeur_col - 16;
                    t->origine = "titre-colonne";
                    titre = NULL;
                }
            }
            free(titre);
            valeur_liberer(&colonne);
        }
        y += hauteur_ligne;
    }
    if (source != NULL && source->type == V_LISTE) {
        size_t lignes = liste_taille(source->comme.objet);
        double largeur_col = noeud->cw / (double)ncolonnes;

        for (size_t r = 0; r < lignes; r++) {
            Valeur ligne = liste_obtenir(source->comme.objet, r);

            if (r % 2 == 1) {
                ajouter_rect(liste, x, y, noeud->cw, hauteur_ligne,
                             page_couleur_rgba(1, 1, 1, 0.025), 0, "ligne-tableau");
            }
            for (size_t c = 0; c < ncolonnes; c++) {
                Valeur colonne = liste_obtenir(colonnes->comme.objet, c);
                char *stockage = NULL;
                const char *cle = cle_colonne(&colonne, c, &stockage);
                char *texte = valeur_cellule(&ligne, cle);

                if (texte != NULL && texte[0] != '\0') {
                    PageCommande *t = page_liste_dessin_ajouter(liste, PAGE_DESSIN_TEXTE);

                    if (t != NULL) {
                        t->texte = texte;
                        t->police = page_dupliquer(noeud->style.police);
                        t->taille = noeud->style.taille;
                        t->couleur = noeud->style.couleur;
                        t->x = x + largeur_col * (double)c + 12;
                        t->y = y + (hauteur_ligne - noeud->style.taille * 1.3) / 2;
                        t->largeur = largeur_col - 16;
                        t->origine = "cellule";
                        texte = NULL;
                    }
                }
                free(texte);
                valeur_liberer(&colonne);
            }
            y += hauteur_ligne;
            valeur_liberer(&ligne);
        }
    }
    (void)backend;
}

static void dessiner_pagination(PageNoeud *noeud, PageListeDessin *liste)
{
    double total = page_noeud_nombre_attribut(noeud, "total", 0);
    double courante = page_noeud_nombre_attribut(noeud, "page_courante", 1);
    double taille = page_noeud_nombre_attribut(noeud, "taille_page", 10);
    int pages = taille > 0 ? (int)((total + taille - 1) / taille) : 1;
    double x = noeud->cx;
    double y = noeud->cy + 4;

    if (pages < 1) pages = 1;
    if (pages > 8) pages = 8;
    for (int i = 1; i <= pages; i++) {
        bool actif = (double)i == courante;
        PageCommande *t;

        ajouter_rect(liste, x, y, 32, 28,
                     actif ? page_couleur_rgba(0.30, 0.63, 1, 1)
                           : page_couleur_rgba(1, 1, 1, 0.05),
                     6, "page-pagination");
        t = page_liste_dessin_ajouter(liste, PAGE_DESSIN_TEXTE);
        if (t != NULL) {
            char tampon[16];

            snprintf(tampon, sizeof tampon, "%d", i);
            t->texte = page_dupliquer(tampon);
            t->police = page_dupliquer(noeud->style.police);
            t->taille = 12;
            t->couleur = actif ? page_couleur_rgba(1, 1, 1, 1)
                               : noeud->style.couleur;
            t->x = x + 8;
            t->y = y + 6;
            t->largeur = 16;
            t->hauteur = 16;
            t->alignement = PAGE_TEXTE_CENTRE;
            t->origine = "page";
        }
        x += 38;
    }
}

static void dessiner_liste(PageNoeud *noeud, PageListeDessin *liste)
{
    const Valeur *source = page_noeud_attribut(noeud, "source");
    double y = noeud->cy;
    double hauteur = 30;

    if (source == NULL || source->type != V_LISTE) {
        return;
    }
    for (size_t i = 0; i < liste_taille(source->comme.objet); i++) {
        Valeur element = liste_obtenir(source->comme.objet, i);
        char *texte = page_valeur_vers_affichage(&element);
        PageCommande *t;

        if (i % 2 == 1) {
            ajouter_rect(liste, noeud->cx, y, noeud->cw, hauteur,
                         page_couleur_rgba(1, 1, 1, 0.03), 0, "ligne-liste");
        }
        t = page_liste_dessin_ajouter(liste, PAGE_DESSIN_TEXTE);
        if (t != NULL) {
            t->texte = texte;
            t->police = page_dupliquer(noeud->style.police);
            t->taille = noeud->style.taille;
            t->couleur = noeud->style.couleur;
            t->x = noeud->cx + 12;
            t->y = y + (hauteur - noeud->style.taille * 1.3) / 2;
            t->largeur = noeud->cw - 24;
            t->origine = "élément-liste";
            texte = NULL;
        }
        free(texte);
        valeur_liberer(&element);
        y += hauteur;
    }
}

static double valeur_numerique(const Valeur *v, double defaut)
{
    if (v != NULL && v->type == V_NOMBRE) {
        return v->comme.nombre;
    }
    return defaut;
}

static void dessiner_graphique(PageNoeud *noeud, PageListeDessin *liste)
{
    const Valeur *donnees = page_noeud_attribut(noeud, "données");

    if (donnees == NULL) {
        donnees = page_noeud_attribut(noeud, "donnees");
    }
    if (donnees == NULL) {
        donnees = page_noeud_attribut(noeud, "série");
    }
    if (donnees == NULL) {
        donnees = page_noeud_attribut(noeud, "serie");
    }
    if (donnees == NULL || donnees->type != V_LISTE) {
        return;
    }
    {
        size_t n = liste_taille(donnees->comme.objet);
        const char *type = page_noeud_texte_attribut(noeud, "type_graphique");
        double gauche = noeud->cx + 36;
        double droite = noeud->cx + noeud->cw - 12;
        double haut = noeud->cy + 12;
        double bas = noeud->cy + noeud->ch - 26;
        double max = 1;
        PageCouleur accent = page_couleur_rgba(0.30, 0.63, 1.0, 1);

        if (n == 0) {
            return;
        }
        for (size_t i = 0; i < n; i++) {
            Valeur e = liste_obtenir(donnees->comme.objet, i);
            double v = e.type == V_NOMBRE ? e.comme.nombre
                                          : valeur_numerique(
                                                dictionnaire_chercher(
                                                    e.comme.objet, "y"), 0);

            if (v > max) max = v;
            valeur_liberer(&e);
        }
        /* axes */
        {
            PageCommande *axe = page_liste_dessin_ajouter(liste, PAGE_DESSIN_LIGNE);

            if (axe != NULL) {
                axe->points = calloc(2, sizeof *axe->points);
                if (axe->points != NULL) {
                    axe->points[0] = (PagePoint){gauche, haut};
                    axe->points[1] = (PagePoint){gauche, bas};
                    axe->nombre_points = 2;
                }
                axe->bord = 1;
                axe->couleur = page_couleur_rgba(1, 1, 1, 0.18);
                axe->remplir = false;
                axe->origine = "axe-y";
            }
        }
        {
            PageCommande *axe = page_liste_dessin_ajouter(liste, PAGE_DESSIN_LIGNE);

            if (axe != NULL) {
                axe->points = calloc(2, sizeof *axe->points);
                if (axe->points != NULL) {
                    axe->points[0] = (PagePoint){gauche, bas};
                    axe->points[1] = (PagePoint){droite, bas};
                    axe->nombre_points = 2;
                }
                axe->bord = 1;
                axe->couleur = page_couleur_rgba(1, 1, 1, 0.18);
                axe->remplir = false;
                axe->origine = "axe-x";
            }
        }
        if (type != NULL && strcmp(type, "barres") == 0) {
            double pas = (droite - gauche) / (double)n;

            for (size_t i = 0; i < n; i++) {
                Valeur e = liste_obtenir(donnees->comme.objet, i);
                double v = e.type == V_NOMBRE ? e.comme.nombre
                                              : valeur_numerique(
                                                    dictionnaire_chercher(
                                                        e.comme.objet, "y"), 0);
                double h = (v / max) * (bas - haut);

                ajouter_rect(liste, gauche + pas * (double)i + pas * 0.2,
                             bas - h, pas * 0.6, h, accent, 3, "barre");
                valeur_liberer(&e);
            }
        } else if (type != NULL && strcmp(type, "camembert") == 0) {
            double cx = (gauche + droite) / 2;
            double cy = (haut + bas) / 2;
            double rayon = fmin((droite - gauche), (bas - haut)) / 2;
            double angle = -M_PI / 2;

            for (size_t i = 0; i < n; i++) {
                Valeur e = liste_obtenir(donnees->comme.objet, i);
                double v = e.type == V_NOMBRE ? e.comme.nombre
                                              : valeur_numerique(
                                                    dictionnaire_chercher(
                                                        e.comme.objet, "y"), 0);
                double part = v / max;
                double fin = angle + part * 2 * M_PI;
                PageCommande *c = page_liste_dessin_ajouter(liste, PAGE_DESSIN_CHEMIN);

                if (c != NULL) {
                    size_t etapes = 18;
                    c->points = calloc(etapes + 2, sizeof *c->points);
                    if (c->points != NULL) {
                        c->points[0] = (PagePoint){cx, cy};
                        for (size_t k = 0; k <= etapes; k++) {
                            double a = angle + (fin - angle) * (double)k / etapes;
                            c->points[k + 1] = (PagePoint){cx + cos(a) * rayon,
                                                           cy + sin(a) * rayon};
                        }
                        c->nombre_points = etapes + 2;
                    }
                    c->couleur = page_couleur_rgba(0.25 + 0.08 * (double)i,
                                                   0.5 + 0.05 * (double)i,
                                                   0.95 - 0.06 * (double)i, 1);
                    c->remplir = true;
                    c->origine = "part-camembert";
                }
                angle = fin;
                valeur_liberer(&e);
            }
        } else if (type != NULL && strcmp(type, "nuage") == 0) {
            double pas = n > 1 ? (droite - gauche) / (double)(n - 1) : 0;

            for (size_t i = 0; i < n; i++) {
                Valeur e = liste_obtenir(donnees->comme.objet, i);
                double v = e.type == V_NOMBRE ? e.comme.nombre
                                              : valeur_numerique(
                                                    dictionnaire_chercher(
                                                        e.comme.objet, "y"), 0);
                PageCommande *p = page_liste_dessin_ajouter(liste, PAGE_DESSIN_CERCLE);

                if (p != NULL) {
                    p->x = gauche + pas * (double)i - 3;
                    p->y = bas - (v / max) * (bas - haut) - 3;
                    p->largeur = 6;
                    p->hauteur = 6;
                    p->couleur = accent;
                    p->origine = "point";
                }
                valeur_liberer(&e);
            }
        } else {
            PageCommande *ligne = page_liste_dessin_ajouter(liste, PAGE_DESSIN_CHEMIN);

            if (ligne != NULL) {
                ligne->points = calloc(n, sizeof *ligne->points);
                if (ligne->points != NULL) {
                    for (size_t i = 0; i < n; i++) {
                        Valeur e = liste_obtenir(donnees->comme.objet, i);
                        double v = e.type == V_NOMBRE
                                       ? e.comme.nombre
                                       : valeur_numerique(
                                             dictionnaire_chercher(e.comme.objet, "y"), 0);
                        double x = n > 1 ? gauche + (droite - gauche) * (double)i /
                                                       (double)(n - 1)
                                         : gauche;
                        ligne->points[i] = (PagePoint){x,
                                                       bas - (v / max) * (bas - haut)};
                        valeur_liberer(&e);
                    }
                    ligne->nombre_points = n;
                }
                ligne->couleur = accent;
                ligne->bord = 2.2;
                ligne->remplir = false;
                ligne->origine = "courbe";
            }
        }
    }
}

/* ------------------------------------------------------------------
 * Peinture récursive
 * ------------------------------------------------------------------ */
static void peindre_noeud(PageNoeud *noeud, PageListeDessin *liste,
                          const PageBackend *backend)
{
    bool est_onglet_ferme = page_texte_egal(noeud->type, "onglet") &&
                            page_noeud_bool_attribut(noeud, "fermé");
    bool est_modal = page_texte_egal(noeud->type, "modal") ||
                     page_texte_egal(noeud->type, "tiroir");

    if (!noeud->style.visible || est_onglet_ferme) {
        return;
    }
    if (est_modal && !page_noeud_bool_attribut(noeud, "ouvert")) {
        return;
    }
    dessiner_fond(noeud, liste);

    if (noeud->type != NULL) {
        if (page_texte_egal(noeud->type, "champ") ||
            page_texte_egal(noeud->type, "champ_secret") ||
            page_texte_egal(noeud->type, "zone_texte")) {
            dessiner_editable(noeud, liste, backend);
        } else if (page_texte_egal(noeud->type, "case")) {
            dessiner_case(noeud, liste, false);
        } else if (page_texte_egal(noeud->type, "radio")) {
            dessiner_case(noeud, liste, true);
        } else if (page_texte_egal(noeud->type, "interrupteur")) {
            dessiner_interrupteur(noeud, liste);
        } else if (page_texte_egal(noeud->type, "progression")) {
            dessiner_progression(noeud, liste, false);
        } else if (page_texte_egal(noeud->type, "curseur")) {
            dessiner_progression(noeud, liste, true);
        } else if (page_texte_egal(noeud->type, "sélection") ||
                   page_texte_egal(noeud->type, "selection")) {
            dessiner_selection(noeud, liste, backend);
        } else if (page_texte_egal(noeud->type, "tableau")) {
            dessiner_tableau(noeud, liste, backend);
        } else if (page_texte_egal(noeud->type, "liste")) {
            dessiner_liste(noeud, liste);
        } else if (page_texte_egal(noeud->type, "graphique")) {
            dessiner_graphique(noeud, liste);
        } else if (page_texte_egal(noeud->type, "pagination")) {
            dessiner_pagination(noeud, liste);
        } else if (page_texte_egal(noeud->type, "séparateur") ||
                   page_texte_egal(noeud->type, "separateur")) {
            /* fond déjà dessiné */
        } else if (page_texte_egal(noeud->type, "vide")) {
            /* rien */
        } else if (noeud->a_texte && noeud->nombre_lignes > 0) {
            dessiner_texte_simple(noeud, liste, noeud->texte, noeud->style.couleur);
        }
    }

    {
        bool couper = page_texte_egal(noeud->type, "défilement") ||
                      page_texte_egal(noeud->type, "defilement") ||
                      page_texte_egal(noeud->type, "liste") ||
                      page_texte_egal(noeud->type, "tableau") ||
                      noeud->style.couper_texte;
        if (couper) {
            PageCommande *c = page_liste_dessin_ajouter(liste, PAGE_DESSIN_CLIP);

            if (c != NULL) {
                c->x = noeud->cx;
                c->y = noeud->cy;
                c->largeur = noeud->cw;
                c->hauteur = noeud->ch;
            }
        }
        for (size_t i = 0; i < noeud->nombre_enfants; i++) {
            peindre_noeud(noeud->enfants[i], liste, backend);
        }
        if (couper) {
            page_liste_dessin_ajouter(liste, PAGE_DESSIN_FIN_CLIP);
        }
    }

    if (page_texte_egal(noeud->type, "défilement") ||
        page_texte_egal(noeud->type, "defilement") ||
        page_texte_egal(noeud->type, "liste") ||
        page_texte_egal(noeud->type, "tableau")) {
        dessiner_barre_defilement(noeud, liste);
    }
}

void page_peindre_arbre(PageRuntime *rt, PageListeDessin *liste,
                        const PageBackend *backend)
{
    PageCouleur fond = page_couleur_rgba(0.043, 0.063, 0.09, 1);

    if (rt == NULL || rt->racine == NULL || liste == NULL) {
        return;
    }
    if (rt->racine->style.a_fond) {
        fond = rt->racine->style.fond;
    }
    ajouter_rect(liste, 0, 0, rt->largeur, rt->hauteur, fond, 0, "page");
    peindre_noeud(rt->racine, liste, backend);
}
