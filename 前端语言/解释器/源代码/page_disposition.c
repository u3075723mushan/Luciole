#include "page_disposition.h"

#include "page_runtime_interne.h"

#include "page_grammaire.h"
#include "page_util.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------------
 * Mesure de texte
 * ------------------------------------------------------------------ */
static double largeur_fallback(const char *texte, size_t longueur, double taille)
{
    double largeur = 0;
    size_t i = 0;

    while (i < longueur) {
        size_t avance = 0;
        uint32_t cp = page_utf8_decoder(texte + i, &avance);

        if (avance == 0) {
            break;
        }
        if (cp < 0x80) {
            if (cp == ' ') {
                largeur += taille * 0.28;
            } else if (cp == 'i' || cp == 'l' || cp == 'j' || cp == 't') {
                largeur += taille * 0.32;
            } else {
                largeur += taille * 0.56;
            }
        } else if (cp >= 0x2E80 && cp <= 0x9FFF) {
            largeur += taille * 1.0;
        } else if (cp >= 0xFF00 && cp <= 0xFF60) {
            largeur += taille * 1.0;
        } else {
            largeur += taille * 0.62;
        }
        i += avance;
    }
    return largeur;
}

static double mesurer_largeur(const PageBackend *backend, const PageNoeud *noeud,
                              const char *texte, size_t longueur)
{
    if (texte == NULL) {
        return 0;
    }
    if (backend != NULL && backend->largeur_texte != NULL) {
        return backend->largeur_texte(backend->contexte, texte, longueur,
                                      noeud->style.police, noeud->style.taille,
                                      noeud->style.gras, noeud->style.italique);
    }
    return largeur_fallback(texte, longueur, noeud->style.taille);
}

/* « interligne » est un ratio dont 1.35 est la valeur normale : la hauteur
 * de ligne de la police sert de base, puis le ratio l’allonge ou la
 * resserre. Au ratio par défaut la mise en page est donc inchangée. */
static double hauteur_ligne_noeud(const PageBackend *backend, const PageNoeud *noeud)
{
    double base;

    if (backend != NULL && backend->hauteur_ligne != NULL) {
        base = backend->hauteur_ligne(backend->contexte, noeud->style.police,
                                      noeud->style.taille, noeud->style.gras,
                                      noeud->style.italique);
    } else {
        base = noeud->style.taille * 1.28;
    }
    if (noeud->style.interligne > 0 && noeud->style.interligne != 1.35) {
        base *= noeud->style.interligne / 1.35;
    }
    return base;
}

static bool texte_sans_retour(const PageNoeud *noeud)
{
    return page_texte_egal(noeud->type, "champ") ||
           page_texte_egal(noeud->type, "champ_secret") ||
           page_texte_egal(noeud->type, "bouton") ||
           page_texte_egal(noeud->type, "badge") ||
           page_texte_egal(noeud->type, "étiquette") ||
           page_texte_egal(noeud->type, "etiquette");
}

static bool point_de_coupe(uint32_t cp)
{
    if (cp == ' ' || cp == '\t' || cp == '-' || cp == '/' || cp == ',' ||
        cp == '.' || cp == ';' || cp == ':') {
        return true;
    }
    return (cp >= 0x2E80 && cp <= 0x9FFF) || (cp >= 0xAC00 && cp <= 0xD7AF) ||
           (cp >= 0xFF00 && cp <= 0xFF60);
}

static void ajouter_ligne(PageNoeud *noeud, const char *texte, size_t longueur,
                          double largeur)
{
    PageNoeud *n = noeud;
    char **lignes = realloc(n->lignes, (n->nombre_lignes + 1) * sizeof *lignes);
    double *largeurs;

    if (lignes == NULL) {
        return;
    }
    n->lignes = lignes;
    largeurs = realloc(n->largeurs_lignes,
                       (n->nombre_lignes + 1) * sizeof *largeurs);
    if (largeurs == NULL) {
        return;
    }
    n->largeurs_lignes = largeurs;
    n->lignes[n->nombre_lignes] = page_dupliquer_n(texte, longueur);
    n->largeurs_lignes[n->nombre_lignes] = largeur;
    n->nombre_lignes++;
}

static void liberer_lignes(PageNoeud *noeud)
{
    if (noeud->nombre_lignes > 0 && noeud->lignes == NULL) {
        fprintf(stderr, "CORRUPTION lignes noeud=%p type=%s n=%zu\n",
                (void*)noeud, noeud->type != NULL ? noeud->type : "?",
                noeud->nombre_lignes);
        noeud->nombre_lignes = 0;
        return;
    }
    for (size_t i = 0; i < noeud->nombre_lignes; i++) {
        free(noeud->lignes[i]);
    }
    free(noeud->lignes);
    free(noeud->largeurs_lignes);
    noeud->lignes = NULL;
    noeud->largeurs_lignes = NULL;
    noeud->nombre_lignes = 0;
}

/* Découpe le texte en lignes selon la largeur disponible. */
static void disposer_texte(PageNoeud *noeud, double largeur_dispo,
                           const PageBackend *backend, double *largeur_max,
                           double *hauteur)
{
    const char *texte = noeud->texte != NULL ? noeud->texte : "";
    double hauteur_ligne = hauteur_ligne_noeud(backend, noeud);
    size_t i = 0;
    PageTampon ligne;
    double largeur_ligne = 0;
    double max_largeur = 0;
    bool sans_retour = texte_sans_retour(noeud);

    liberer_lignes(noeud);
    noeud->hauteur_ligne = hauteur_ligne;
    page_tampon_init(&ligne);

    if (texte[0] == '\0') {
        *largeur_max = 0;
        *hauteur = hauteur_ligne;
        return;
    }

    while (texte[i] != '\0') {
        size_t avance = 0;
        if (texte[i] == '\n') {
            ajouter_ligne(noeud, ligne.donnees != NULL ? ligne.donnees : "",
                          ligne.longueur, largeur_ligne);
            if (largeur_ligne > max_largeur) {
                max_largeur = largeur_ligne;
            }
            page_tampon_vider(&ligne);
            largeur_ligne = 0;
            i++;
            continue;
        }
        page_utf8_decoder(texte + i, &avance);
        if (avance == 0) {
            break;
        }
        /* accumule le caractère */
        page_tampon_ajouter(&ligne, texte + i, avance);
        {
            double candidate = mesurer_largeur(backend, noeud, ligne.donnees,
                                               ligne.longueur);

            if (!sans_retour && largeur_dispo > 0 && candidate > largeur_dispo &&
                ligne.longueur > (size_t)avance) {
                /* coupe au dernier point de coupe, sinon avant le caractère */
                size_t coupe = ligne.longueur - avance;
                size_t octets = page_utf8_octets(ligne.donnees, 0);

                while (coupe > 0) {
                    size_t arriere = 0;
                    uint32_t precedent;

                    /* recule d’un point de code */
                    octets = 0;
                    while (octets < coupe) {
                        size_t a = 0;
                        page_utf8_decoder(ligne.donnees + octets, &a);
                        if (a == 0) break;
                        octets += a;
                    }
                    if (octets >= coupe) {
                        /* octets est la fin de la chaîne jusqu’au caractère */
                        size_t position = 0;
                        size_t dernier = 0;

                        while (position + 1 < coupe) {
                            size_t a = 0;
                            precedent = page_utf8_decoder(ligne.donnees + position, &a);
                            if (a == 0) break;
                            position += a;
                            if (point_de_coupe(precedent)) {
                                dernier = position;
                            }
                        }
                        arriere = dernier > 0 ? dernier : position;
                        if (arriere == 0) {
                            arriere = coupe;
                        }
                    } else {
                        arriere = coupe;
                    }
                    coupe = arriere;
                    break;
                }
                {
                    size_t coupe_octets = page_utf8_octets(ligne.donnees,
                                                           utf8_longueur(
                                                               ligne.donnees));
                    size_t garder = coupe;
                    (void)coupe_octets;
                    /* la coupe est exprimée en octets */
                    while (garder > 0 && garder < ligne.longueur &&
                           ((unsigned char)ligne.donnees[garder] & 0xC0) == 0x80) {
                        garder--;
                    }
                    ajouter_ligne(noeud, ligne.donnees, garder,
                                  mesurer_largeur(backend, noeud, ligne.donnees, garder));
                    {
                        double l = noeud->largeurs_lignes[noeud->nombre_lignes - 1];
                        if (l > max_largeur) max_largeur = l;
                    }
                    {
                        size_t reste_debut = garder;
                        size_t reste = ligne.longueur - garder;

                        while (reste > 0 &&
                               (ligne.donnees[reste_debut] == ' ' ||
                                ligne.donnees[reste_debut] == '\t')) {
                            reste_debut++;
                            reste--;
                        }
                        memmove(ligne.donnees, ligne.donnees + reste_debut, reste);
                        ligne.longueur = reste;
                        if (ligne.donnees != NULL) {
                            ligne.donnees[reste] = '\0';
                        }
                        largeur_ligne = mesurer_largeur(backend, noeud,
                                                        ligne.donnees, ligne.longueur);
                    }
                }
            } else {
                largeur_ligne = candidate;
            }
        }
        i += avance;
    }
    if (ligne.longueur > 0 || noeud->nombre_lignes == 0) {
        double l = mesurer_largeur(backend, noeud, ligne.donnees, ligne.longueur);

        ajouter_ligne(noeud, ligne.donnees != NULL ? ligne.donnees : "",
                      ligne.longueur, l);
        if (l > max_largeur) {
            max_largeur = l;
        }
    }
    page_tampon_liberer(&ligne);
    *largeur_max = max_largeur;
    *hauteur = (double)noeud->nombre_lignes * hauteur_ligne;
}

/* ------------------------------------------------------------------
 * Mesure
 * ------------------------------------------------------------------ */
static void mesurer(PageNoeud *noeud, double largeur_disponible,
                    const PageBackend *backend, double *largeur, double *hauteur);

static double espace_enfants(const PageNoeud *noeud, size_t nombre)
{
    return nombre > 1 ? noeud->style.espace * (double)(nombre - 1) : 0;
}

static void mesurer_conteneur(PageNoeud *noeud, double largeur_dispo,
                              const PageBackend *backend, double *largeur,
                              double *hauteur)
{
    double l = 0, h = 0;
    double interieur;
    size_t n = noeud->nombre_enfants;

    interieur = largeur_dispo > 0
                    ? largeur_dispo - noeud->style.marge[1] - noeud->style.marge[3] -
                          2 * noeud->style.bord
                    : -1;

    if (noeud->style.disposition == PAGE_DISPOSITION_RANGEE) {
        double total = 0;
        double hmax = 0;

        for (size_t i = 0; i < n; i++) {
            double cl = 0, ch = 0;

            mesurer(noeud->enfants[i], -1, backend, &cl, &ch);
            total += cl;
            if (ch > hmax) hmax = ch;
        }
        l = total + espace_enfants(noeud, n);
        h = hmax;
        if (noeud->style.enrouler && interieur > 0 && l > interieur) {
            /* enroulement simple en lignes de largeur fixe */
            double y = 0, x = 0, ligne_h = 0, max_x = 0;
            for (size_t i = 0; i < n; i++) {
                double cl = 0, ch = 0;
                mesurer(noeud->enfants[i], -1, backend, &cl, &ch);
                if (x > 0 && x + cl > interieur) {
                    y += ligne_h + noeud->style.espace;
                    x = 0;
                    ligne_h = 0;
                }
                x += cl + noeud->style.espace;
                if (x - noeud->style.espace > max_x) max_x = x - noeud->style.espace;
                if (ch > ligne_h) ligne_h = ch;
            }
            l = max_x;
            h = y + ligne_h;
        }
    } else if (noeud->style.disposition == PAGE_DISPOSITION_GRILLE) {
        int cols = noeud->style.colonnes;
        double ecart = noeud->style.ecart > 0 ? noeud->style.ecart : noeud->style.espace;
        double cellule = interieur > 0 && cols > 0
                             ? (interieur - ecart * (cols - 1)) / cols
                             : -1;
        double y = 0;

        if (cols < 1) cols = 1;
        for (size_t i = 0; i < n; i += (size_t)cols) {
            double ligne_h = 0;

            for (size_t k = 0; k < (size_t)cols && i + k < n; k++) {
                double cl = 0, ch = 0;

                mesurer(noeud->enfants[i + k], cellule, backend, &cl, &ch);
                if (ch > ligne_h) ligne_h = ch;
                if (cl > l) l = cl;
            }
            y += ligne_h;
            if (i + (size_t)cols < n) y += ecart;
        }
        h = y;
        if (interieur > 0) {
            l = interieur;
        }
    } else if (noeud->style.disposition == PAGE_DISPOSITION_EMPILE ||
               noeud->style.disposition == PAGE_DISPOSITION_ABSOLU) {
        for (size_t i = 0; i < n; i++) {
            double cl = 0, ch = 0;

            mesurer(noeud->enfants[i], interieur, backend, &cl, &ch);
            if (cl > l) l = cl;
            if (ch > h) h = ch;
        }
    } else {
        double y = 0;

        for (size_t i = 0; i < n; i++) {
            double cl = 0, ch = 0;

            mesurer(noeud->enfants[i], interieur, backend, &cl, &ch);
            if (cl > l) l = cl;
            y += ch;
        }
        h = y + espace_enfants(noeud, n);
    }

    *largeur = l;
    *hauteur = h;
}

static void mesurer(PageNoeud *noeud, double largeur_disponible,
                    const PageBackend *backend, double *largeur, double *hauteur)
{
    double l = 0, h = 0;
    double interieur = largeur_disponible > 0
                           ? largeur_disponible - noeud->style.marge[1] -
                                 noeud->style.marge[3] - 2 * noeud->style.bord
                           : -1;
    PageGenreElement genre = page_grammaire_element(noeud->type);

    if (page_texte_egal(noeud->type, "tableau")) {
        const Valeur *source = page_noeud_attribut(noeud, "source");
        double lignes = source != NULL && source->type == V_LISTE
                            ? (double)liste_taille(source->comme.objet) : 0;
        double ltable = noeud->style.largeur >= 0 ? noeud->style.largeur : interieur;

        if (ltable <= 0) ltable = 0;
        l = ltable;
        h = 38 + lignes * 34 + noeud->style.marge[0] + noeud->style.marge[2];
        if (noeud->style.hauteur >= 0) h = noeud->style.hauteur;
        *largeur = l + noeud->style.marge[1] + noeud->style.marge[3] +
                   2 * noeud->style.bord;
        *hauteur = h;
        return;
    }
    if (page_texte_egal(noeud->type, "liste")) {
        const Valeur *source = page_noeud_attribut(noeud, "source");
        double lignes = source != NULL && source->type == V_LISTE
                            ? (double)liste_taille(source->comme.objet) : 0;
        double lliste = noeud->style.largeur >= 0 ? noeud->style.largeur : interieur;

        if (lliste <= 0) lliste = 0;
        *largeur = lliste + noeud->style.marge[1] + noeud->style.marge[3] +
                   2 * noeud->style.bord;
        *hauteur = 30 + lignes * 30 + noeud->style.marge[0] +
                   noeud->style.marge[2];
        if (noeud->style.hauteur >= 0) *hauteur = noeud->style.hauteur;
        return;
    }
    if (page_texte_egal(noeud->type, "pagination")) {
        *largeur = (interieur > 0 ? interieur : 300);
        *hauteur = 36;
        return;
    }
    if (page_texte_egal(noeud->type, "onglets")) {
        *largeur = interieur > 0 ? interieur : 400;
        *hauteur = noeud->style.hauteur >= 0 ? noeud->style.hauteur : 40;
        return;
    }
    if (noeud->a_texte && noeud->texte != NULL) {
        bool etiquette = page_texte_egal(noeud->type, "champ") ||
                         page_texte_egal(noeud->type, "champ_secret") ||
                         page_texte_egal(noeud->type, "zone_texte");
        double lmax = 0, htexte = 0;
        double dispo = noeud->style.largeur >= 0
                           ? noeud->style.largeur - noeud->style.marge[1] -
                                 noeud->style.marge[3] - 2 * noeud->style.bord
                           : interieur;

        disposer_texte(noeud, dispo, backend, &lmax, &htexte);
        if (etiquette) {
            /* le libellé est placé au-dessus de la zone de saisie */
            h = htexte + noeud->style.taille * 1.25 + 6;
            l = lmax;
        } else {
            l = lmax;
            h = htexte;
        }
    }

    if (genre == PAGE_ELEMENT_CONTENEUR || noeud->nombre_enfants > 0) {
        double ll = 0, hh = 0;

        mesurer_conteneur(noeud, largeur_disponible, backend, &ll, &hh);
        if (ll > l) l = ll;
        h += hh;
        /* Un conteneur défilant garde la hauteur imposée : c’est elle qui
         * définit la fenêtre de défilement, pas son contenu. */
        if ((page_texte_egal(noeud->type, "défilement") ||
             page_texte_egal(noeud->type, "defilement")) &&
            noeud->style.hauteur >= 0) {
            h = noeud->style.hauteur;
        }
        if (noeud->a_texte && noeud->nombre_enfants > 0) {
            h += noeud->style.espace;
        }
    } else if (page_texte_egal(noeud->type, "séparateur") ||
               page_texte_egal(noeud->type, "separateur")) {
        l = l > 0 ? l : (interieur > 0 ? interieur : 100);
        h = h > 0 ? h : 1;
    } else if (page_texte_egal(noeud->type, "vide")) {
        double valeur = page_noeud_nombre_attribut(noeud, "hauteur", 12);

        h = valeur;
        l = 0;
    } else if (page_texte_egal(noeud->type, "progression") ||
               page_texte_egal(noeud->type, "curseur")) {
        if (h <= 0) h = 8;
        if (l <= 0) l = interieur > 0 ? interieur : 120;
    } else if (page_texte_egal(noeud->type, "case") ||
               page_texte_egal(noeud->type, "radio") ||
               page_texte_egal(noeud->type, "interrupteur")) {
        if (h <= 0) h = 22;
        if (l <= 0) l = 22;
    } else if (page_texte_egal(noeud->type, "image") ||
               page_texte_egal(noeud->type, "icône") ||
               page_texte_egal(noeud->type, "icone")) {
        if (h <= 0) h = 120;
        if (l <= 0) l = interieur > 0 ? interieur : 160;
    }

    if (noeud->style.largeur >= 0) l = noeud->style.largeur;
    if (noeud->style.hauteur >= 0) h = noeud->style.hauteur;
    if (l < noeud->style.min_largeur) l = noeud->style.min_largeur;
    if (h < noeud->style.min_hauteur) h = noeud->style.min_hauteur;
    if (l > noeud->style.max_largeur) l = noeud->style.max_largeur;
    if (h > noeud->style.max_hauteur) h = noeud->style.max_hauteur;

    /* boîte de bordure : ajoute marges et bord */
    l += noeud->style.marge[1] + noeud->style.marge[3] + 2 * noeud->style.bord;
    h += noeud->style.marge[0] + noeud->style.marge[2] + 2 * noeud->style.bord;

    *largeur = l;
    *hauteur = h;
}

void page_mesurer_noeud(PageNoeud *noeud, double largeur_disponible,
                        double *largeur, double *hauteur,
                        const PageBackend *backend)
{
    if (noeud == NULL) {
        *largeur = 0;
        *hauteur = 0;
        return;
    }
    mesurer(noeud, largeur_disponible, backend, largeur, hauteur);
}

/* ------------------------------------------------------------------
 * Placement
 * ------------------------------------------------------------------ */
static double position_alignee(PageAlignement alignement, double debut,
                               double disponible, double taille)
{
    switch (alignement) {
    case PAGE_ALIGNER_CENTRE: return debut + (disponible - taille) / 2;
    case PAGE_ALIGNER_FIN: return debut + disponible - taille;
    case PAGE_ALIGNER_ETIRE:
    case PAGE_ALIGNER_DEBUT:
    default: return debut;
    }
}

static void placer_enfant_texte(PageNoeud *noeud, const PageBackend *backend,
                                double largeur)
{
    if (noeud->a_texte && noeud->texte != NULL) {
        double lmax = 0, h = 0;

        disposer_texte(noeud, largeur, backend, &lmax, &h);
    }
}

static void placer(PageNoeud *noeud, double x, double y, double largeur,
                   double hauteur, const PageBackend *backend)
{
    double interieur_l;
    double interieur_h;
    double cx, cy;

    noeud->x = x;
    noeud->y = y;
    noeud->largeur = largeur;
    noeud->hauteur = hauteur;

    cx = x + noeud->style.marge[3] + noeud->style.bord;
    cy = y + noeud->style.marge[0] + noeud->style.bord;
    interieur_l = largeur - noeud->style.marge[1] - noeud->style.marge[3] -
                  2 * noeud->style.bord;
    interieur_h = hauteur - noeud->style.marge[0] - noeud->style.marge[2] -
                  2 * noeud->style.bord;
    if (interieur_l < 0) interieur_l = 0;
    if (interieur_h < 0) interieur_h = 0;
    noeud->cx = cx;
    noeud->cy = cy;
    noeud->cw = interieur_l;
    noeud->ch = interieur_h;

    if (noeud->a_texte && noeud->texte != NULL) {
        placer_enfant_texte(noeud, backend, interieur_l);
    }

    if (noeud->nombre_enfants == 0) {
        return;
    }

    if (noeud->style.disposition == PAGE_DISPOSITION_RANGEE) {
        size_t n = noeud->nombre_enfants;
        double *largs = calloc(n, sizeof *largs);
        double *hauts = calloc(n, sizeof *hauts);
        double total = 0, poids_total = 0, espace_libre;
        double xcourant = cx;
        double ybase = cy;

        if (largs == NULL || hauts == NULL) {
            free(largs);
            free(hauts);
            return;
        }
        for (size_t i = 0; i < n; i++) {
            PageNoeud *e = noeud->enfants[i];

            mesurer(e, interieur_l, backend, &largs[i], &hauts[i]);
            total += largs[i];
            poids_total += e->style.poids;
        }
        total += espace_enfants(noeud, n);
        espace_libre = interieur_l - total;

        if (poids_total > 0 && espace_libre > 0) {
            for (size_t i = 0; i < n; i++) {
                if (noeud->enfants[i]->style.poids > 0) {
                    largs[i] += espace_libre *
                                noeud->enfants[i]->style.poids / poids_total;
                }
            }
        } else if (total > interieur_l && total > 0) {
            double facteur = interieur_l / total;

            for (size_t i = 0; i < n; i++) {
                largs[i] *= facteur;
            }
        }
        if (noeud->style.justifier == PAGE_JUSTIFIER_ESPACE ||
            noeud->style.justifier == PAGE_JUSTIFIER_ENTRE) {
            double reste = interieur_l - total;

            if (reste > 0) {
                double ajout = noeud->style.justifier == PAGE_JUSTIFIER_ESPACE
                                   ? reste / (double)(n + 1)
                                   : (n > 1 ? reste / (double)(n - 1) : 0);

                xcourant += noeud->style.justifier == PAGE_JUSTIFIER_ESPACE
                                ? ajout : 0;
                for (size_t i = 0; i < n; i++) {
                    double h = hauts[i];

                    if (noeud->enfants[i]->style.hauteur >= 0) {
                        h = noeud->enfants[i]->style.hauteur;
                    }
                    if (h > interieur_h) h = interieur_h;
                    placer(noeud->enfants[i], xcourant, ybase, largs[i], h,
                           backend);
                    xcourant += largs[i] + noeud->style.espace + ajout;
                }
                free(largs);
                free(hauts);
                return;
            }
        }
        for (size_t i = 0; i < n; i++) {
            PageNoeud *e = noeud->enfants[i];
            double h = hauts[i];
            double yy = ybase;

            if (e->style.hauteur >= 0) {
                h = e->style.hauteur;
            }
            if (h > interieur_h) h = interieur_h;
            if (e->style.aligner == PAGE_ALIGNER_CENTRE) {
                yy = ybase + (interieur_h - h) / 2;
            } else if (e->style.aligner == PAGE_ALIGNER_FIN) {
                yy = ybase + interieur_h - h;
            } else if (e->style.aligner == PAGE_ALIGNER_ETIRE) {
                h = interieur_h;
            }
            placer(e, xcourant, yy, largs[i], h, backend);
            xcourant += largs[i] + noeud->style.espace;
        }
        free(largs);
        free(hauts);
        return;
    }

    if (noeud->style.disposition == PAGE_DISPOSITION_GRILLE) {
        int cols = noeud->style.colonnes;
        double ecart = noeud->style.ecart > 0 ? noeud->style.ecart
                                              : noeud->style.espace;
        double cellule;
        double ycourant = cy;

        if (cols < 1) cols = 1;
        cellule = (interieur_l - ecart * (cols - 1)) / cols;
        if (cellule < 0) cellule = 0;
        for (size_t i = 0; i < noeud->nombre_enfants; i += (size_t)cols) {
            double ligne_h = 0;

            for (size_t k = 0; k < (size_t)cols &&
                               i + k < noeud->nombre_enfants; k++) {
                double cl = 0, ch = 0;

                mesurer(noeud->enfants[i + k], cellule, backend, &cl, &ch);
                if (ch > ligne_h) ligne_h = ch;
            }
            for (size_t k = 0; k < (size_t)cols &&
                               i + k < noeud->nombre_enfants; k++) {
                double cl = 0, ch = 0;

                mesurer(noeud->enfants[i + k], cellule, backend, &cl, &ch);
                placer(noeud->enfants[i + k],
                       cx + (double)k * (cellule + ecart), ycourant,
                       cellule, ligne_h, backend);
            }
            ycourant += ligne_h + ecart;
        }
        noeud->hauteur_contenu = ycourant - cy;
        return;
    }

    if (noeud->style.disposition == PAGE_DISPOSITION_EMPILE) {
        for (size_t i = 0; i < noeud->nombre_enfants; i++) {
            placer(noeud->enfants[i], cx, cy, interieur_l, interieur_h, backend);
        }
        return;
    }

    if (noeud->style.disposition == PAGE_DISPOSITION_ABSOLU) {
        for (size_t i = 0; i < noeud->nombre_enfants; i++) {
            PageNoeud *e = noeud->enfants[i];
            double cl = 0, ch = 0;
            double ex = cx + e->style.x;
            double ey = cy + e->style.y;

            mesurer(e, interieur_l, backend, &cl, &ch);
            if (e->style.largeur < 0 && e->style.remplir) cl = interieur_l;
            placer(e, ex, ey, cl, e->style.hauteur >= 0 ? e->style.hauteur : ch,
                   backend);
        }
        return;
    }

    /* colonne */
    {
        size_t n = noeud->nombre_enfants;
        double *hauts = calloc(n, sizeof *hauts);
        double *largs = calloc(n, sizeof *largs);
        double total = 0, poids_total = 0;

        if (hauts == NULL || largs == NULL) {
            free(hauts);
            free(largs);
            return;
        }
        for (size_t i = 0; i < n; i++) {
            mesurer(noeud->enfants[i], interieur_l, backend, &largs[i], &hauts[i]);
            total += hauts[i];
            poids_total += noeud->enfants[i]->style.poids;
        }
        total += espace_enfants(noeud, n);
        if (poids_total > 0 && interieur_h > total) {
            double reste = interieur_h - total;

            for (size_t i = 0; i < n; i++) {
                if (noeud->enfants[i]->style.poids > 0) {
                    hauts[i] += reste * noeud->enfants[i]->style.poids / poids_total;
                }
            }
            total = interieur_h;
        }
        {
            double reste = interieur_h - total;
            double ycourant = cy;
            double ajout = 0;

            if (reste > 0) {
                if (noeud->style.justifier == PAGE_JUSTIFIER_CENTRE) {
                    ycourant += reste / 2;
                } else if (noeud->style.justifier == PAGE_JUSTIFIER_FIN) {
                    ycourant += reste;
                } else if (noeud->style.justifier == PAGE_JUSTIFIER_ESPACE) {
                    ajout = n > 0 ? reste / (double)(n + 1) : 0;
                    ycourant += ajout;
                } else if (noeud->style.justifier == PAGE_JUSTIFIER_ENTRE) {
                    ajout = n > 1 ? reste / (double)(n - 1) : 0;
                }
            }
            for (size_t i = 0; i < n; i++) {
                PageNoeud *e = noeud->enfants[i];
                double l = largs[i];
                double ex = cx;

                if (e->style.remplir || e->style.aligner == PAGE_ALIGNER_ETIRE) {
                    l = interieur_l;
                } else if (l > interieur_l) {
                    l = interieur_l;
                }
                ex = position_alignee(e->style.aligner, cx, interieur_l, l);
                if (e->style.largeur >= 0) l = e->style.largeur;
                placer(e, ex, ycourant, l, hauts[i], backend);
                ycourant += hauts[i] + noeud->style.espace + ajout;
            }
            noeud->hauteur_contenu = ycourant - cy;
        }
        free(hauts);
        free(largs);
    }
}

/* ------------------------------------------------------------------
 * Entrée
 * ------------------------------------------------------------------ */
static void appliquer_defilement(PageNoeud *noeud)
{
    for (size_t i = 0; i < noeud->nombre_enfants; i++) {
        PageNoeud *e = noeud->enfants[i];

        e->x -= noeud->defile_x;
        e->y -= noeud->defile_y;
        appliquer_defilement(e);
    }
}

void page_disposer_arbre(PageRuntime *rt, const PageBackend *backend)
{
    PageNoeud *racine;

    if (rt == NULL) {
        return;
    }
    racine = rt->racine;
    if (racine == NULL) {
        return;
    }
    {
        double l = 0, h = 0;

        mesurer(racine, rt->largeur, backend, &l, &h);
    }
    placer(racine, 0, 0, rt->largeur, rt->hauteur, backend);
    appliquer_defilement(racine);
    rt->disposition_sale = false;
    rt->dessin_sale = true;
}
