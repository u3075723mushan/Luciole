#include "rendu_cg.h"

#include <CoreFoundation/CoreFoundation.h>
#include <CoreGraphics/CoreGraphics.h>
#include <CoreText/CoreText.h>
#include <ImageIO/ImageIO.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CACHE_POLICES 32

typedef struct {
    char *nom;
    double taille;
    bool gras;
    bool italique;
    CTFontRef police;
} EntreePolice;

struct PageRenduCg {
    double largeur;
    double hauteur;
    double echelle;
    CGContextRef contexte;
    PageBackend backend;
    EntreePolice polices[CACHE_POLICES];
    size_t nombre_polices;
};

static CFStringRef chaine_cf(const char *texte)
{
    if (texte == NULL) {
        return NULL;
    }
    return CFStringCreateWithCString(NULL, texte, kCFStringEncodingUTF8);
}

static CTFontRef creer_police(const char *nom, double taille, bool gras,
                              bool italique)
{
    CTFontRef police;
    CFStringRef nom_cf = nom != NULL ? chaine_cf(nom) : NULL;

    if (nom_cf != NULL) {
        police = CTFontCreateWithName(nom_cf, taille, NULL);
        CFRelease(nom_cf);
        if (police != NULL && CTFontGetGlyphCount(police) > 0) {
            /* Une police comme Menlo n’a pas de glyphes chinois : sans
             * cascade, le texte CJK de la barre d’onglets sortait vide.
             * On rattache donc la police système en secours. */
            CTFontRef secours = CTFontCreateUIFontForLanguage(
                kCTFontUIFontSystem, taille, NULL);

            if (secours != NULL) {
                CFStringRef cle = kCTFontCascadeListAttribute;
                CFTypeRef valeurs[1] = { secours };
                CFArrayRef liste = CFArrayCreate(NULL, valeurs, 1,
                                                 &kCFTypeArrayCallBacks);
                CFDictionaryRef attributs = CFDictionaryCreate(
                    NULL, (const void **)&cle, (const void **)&liste, 1,
                    &kCFTypeDictionaryKeyCallBacks,
                    &kCFTypeDictionaryValueCallBacks);
                CTFontDescriptorRef base = CTFontCopyFontDescriptor(police);
                CTFontDescriptorRef desc = CTFontDescriptorCreateCopyWithAttributes(
                    base, attributs);

                if (desc != NULL) {
                    CTFontRef avec_secours = CTFontCreateWithFontDescriptor(
                        desc, taille, NULL);

                    if (avec_secours != NULL) {
                        CFRelease(police);
                        police = avec_secours;
                    }
                    CFRelease(desc);
                }
                if (base != NULL) CFRelease(base);
                CFRelease(attributs);
                CFRelease(liste);
            }
            if (secours != NULL) CFRelease(secours);
            return police;
        }
        if (police != NULL) {
            CFRelease(police);
        }
    }
    police = CTFontCreateUIFontForLanguage(kCTFontUIFontSystem, taille, NULL);
    if (police == NULL) {
        return NULL;
    }
    if (gras || italique) {
        CTFontSymbolicTraits traits = 0;

        if (gras) traits |= kCTFontTraitBold;
        if (italique) traits |= kCTFontTraitItalic;
        {
            CTFontRef copie = CTFontCreateCopyWithSymbolicTraits(
                police, taille, NULL, traits, traits);

            if (copie != NULL) {
                CFRelease(police);
                police = copie;
            }
        }
    }
    return police;
}

static CTFontRef police_pour(PageRenduCg *rendu, const char *nom, double taille,
                             bool gras, bool italique)
{
    for (size_t i = 0; i < rendu->nombre_polices; i++) {
        EntreePolice *e = &rendu->polices[i];

        if (e->taille == taille && e->gras == gras && e->italique == italique &&
            ((nom == NULL && e->nom == NULL) ||
             (nom != NULL && e->nom != NULL && strcmp(nom, e->nom) == 0))) {
            return e->police;
        }
    }
    if (rendu->nombre_polices < CACHE_POLICES) {
        EntreePolice *e = &rendu->polices[rendu->nombre_polices++];

        e->nom = nom != NULL ? strdup(nom) : NULL;
        e->taille = taille;
        e->gras = gras;
        e->italique = italique;
        e->police = creer_police(nom, taille, gras, italique);
        return e->police;
    }
    return creer_police(nom, taille, gras, italique);
}

static CFAttributedStringRef chaine_attribuee(PageRenduCg *rendu,
                                              const char *texte, size_t longueur,
                                              const char *police, double taille,
                                              bool gras, bool italique,
                                              PageCouleur couleur)
{
    CFStringRef chaine = CFStringCreateWithBytes(NULL, (const UInt8 *)texte,
                                                 (CFIndex)longueur,
                                                 kCFStringEncodingUTF8, false);
    CFMutableAttributedStringRef attribuee;
    CTFontRef fonte;
    CGColorRef couleur_cg;

    if (chaine == NULL) {
        return NULL;
    }
    attribuee = CFAttributedStringCreateMutable(NULL, 0);
    if (attribuee == NULL) {
        CFRelease(chaine);
        return NULL;
    }
    CFAttributedStringReplaceString(attribuee, CFRangeMake(0, 0), chaine);
    {
        CFIndex unites = CFStringGetLength(chaine);
        CFRange plage = CFRangeMake(0, unites);

        CFRelease(chaine);
        fonte = police_pour(rendu, police, taille, gras, italique);
        if (fonte != NULL) {
            CFAttributedStringSetAttribute(attribuee, plage,
                                           kCTFontAttributeName, fonte);
        }
        couleur_cg = CGColorCreateGenericRGB(couleur.r, couleur.g, couleur.b,
                                            couleur.a);
        if (couleur_cg != NULL) {
            CFAttributedStringSetAttribute(attribuee, plage,
                                           kCTForegroundColorAttributeName, couleur_cg);
            CGColorRelease(couleur_cg);
        }
    }
    return attribuee;
}

static double metrique_largeur(void *contexte, const char *texte, size_t longueur,
                               const char *police, double taille, bool gras,
                               bool italique)
{
    PageRenduCg *rendu = contexte;
    PageCouleur blanc = {1, 1, 1, 1};
    CFAttributedStringRef attribuee;
    CTLineRef ligne;
    double largeur = 0;

    if (texte == NULL || longueur == 0) {
        return 0;
    }
    attribuee = chaine_attribuee(rendu, texte, longueur, police, taille, gras,
                                 italique, blanc);
    if (attribuee == NULL) {
        return 0;
    }
    ligne = CTLineCreateWithAttributedString(attribuee);
    CFRelease(attribuee);
    if (ligne == NULL) {
        return 0;
    }
    largeur = CTLineGetTypographicBounds(ligne, NULL, NULL, NULL);
    CFRelease(ligne);
    return largeur;
}

static double metrique_hauteur(void *contexte, const char *police, double taille,
                               bool gras, bool italique)
{
    PageRenduCg *rendu = contexte;
    CTFontRef fonte = police_pour(rendu, police, taille, gras, italique);

    if (fonte == NULL) {
        return taille * 1.3;
    }
    return CTFontGetAscent(fonte) + CTFontGetDescent(fonte) +
           CTFontGetLeading(fonte) + 1.5;
}

/* ------------------------------------------------------------------
 * Dessin
 * ------------------------------------------------------------------ */
static CGColorRef couleur_cg(PageCouleur c)
{
    return CGColorCreateGenericRGB(c.r, c.g, c.b, c.a);
}

static void appliquer_couleur(CGContextRef ctx, PageCouleur c, bool trait)
{
    CGColorRef couleur = couleur_cg(c);

    if (couleur == NULL) {
        return;
    }
    if (trait) {
        CGContextSetStrokeColorWithColor(ctx, couleur);
    } else {
        CGContextSetFillColorWithColor(ctx, couleur);
    }
    CGColorRelease(couleur);
}

static CGPathRef chemin_rect(double x, double y, double largeur, double hauteur,
                             double rayon)
{
    CGRect rect = CGRectMake(x, y, largeur, hauteur);

    if (rayon > 0) {
        return CGPathCreateWithRoundedRect(rect, rayon, rayon, NULL);
    }
    return CGPathCreateWithRect(rect, NULL);
}

static void dessiner_texte_cg(PageRenduCg *rendu, const PageCommande *c)
{
    CGContextRef ctx = rendu->contexte;
    PageCouleur couleur = c->couleur;
    CFAttributedStringRef attribuee;
    CTLineRef ligne;
    double largeur_texte;
    double x = c->x;
    double taille = c->taille > 0 ? c->taille : 14;

    if (c->texte == NULL) {
        return;
    }
    attribuee = chaine_attribuee(rendu, c->texte, strlen(c->texte), c->police,
                                 taille, c->gras, c->italique, couleur);
    if (attribuee == NULL) {
        return;
    }
    ligne = CTLineCreateWithAttributedString(attribuee);
    CFRelease(attribuee);
    if (ligne == NULL) {
        return;
    }
    largeur_texte = CTLineGetTypographicBounds(ligne, NULL, NULL, NULL);
    if (c->alignement == PAGE_TEXTE_CENTRE) {
        x = c->x + (c->largeur - largeur_texte) / 2;
    } else if (c->alignement == PAGE_TEXTE_DROITE) {
        x = c->x + c->largeur - largeur_texte;
    }
    {
        CTFontRef fonte = police_pour(rendu, c->police, taille, c->gras,
                                      c->italique);
        double ascendant = fonte != NULL ? CTFontGetAscent(fonte)
                                         : taille * 0.8;
        double hauteur = c->hauteur > 0 ? c->hauteur : taille * 1.3;

        CGAffineTransform avant = CGContextGetCTM(ctx);
        CGContextSaveGState(ctx);
        CGContextTranslateCTM(ctx, x, c->y + (hauteur - (ascendant + (fonte != NULL ? CTFontGetDescent(fonte) : taille * 0.2))) / 2 + ascendant);
        CGContextScaleCTM(ctx, 1, -1);
        (void)avant;
        CGContextSetTextPosition(ctx, 0, 0);
        CTLineDraw(ligne, ctx);
        CGContextRestoreGState(ctx);
        if (c->souligne) {
            CGContextSaveGState(ctx);
            appliquer_couleur(ctx, couleur, false);
            CGContextFillRect(ctx, CGRectMake(x, c->y + hauteur - 2,
                                              largeur_texte, 1));
            CGContextRestoreGState(ctx);
        }
    }
    CFRelease(ligne);
}

static void dessiner_rect_cg(PageRenduCg *rendu, const PageCommande *c)
{
    CGContextRef ctx = rendu->contexte;
    CGPathRef chemin = chemin_rect(c->x, c->y, c->largeur, c->hauteur, c->rayon);

    if (chemin == NULL) {
        return;
    }
    if (c->remplir) {
        appliquer_couleur(ctx, c->couleur, false);
        CGContextAddPath(ctx, chemin);
        CGContextFillPath(ctx);
    }
    if (c->bord > 0) {
        appliquer_couleur(ctx, c->couleur, true);
        CGContextSetLineWidth(ctx, c->bord);
        CGContextAddPath(ctx, chemin);
        CGContextStrokePath(ctx);
    }
    CGPathRelease(chemin);
}

static void dessiner_cercle_cg(PageRenduCg *rendu, const PageCommande *c)
{
    CGContextRef ctx = rendu->contexte;
    CGRect rect = CGRectMake(c->x, c->y, c->largeur, c->hauteur);

    if (c->remplir) {
        appliquer_couleur(ctx, c->couleur, false);
        CGContextFillEllipseInRect(ctx, rect);
    }
    if (c->bord > 0) {
        appliquer_couleur(ctx, c->couleur, true);
        CGContextSetLineWidth(ctx, c->bord);
        CGContextStrokeEllipseInRect(ctx, rect);
    }
}

static void dessiner_chemin_cg(PageRenduCg *rendu, const PageCommande *c)
{
    CGContextRef ctx = rendu->contexte;

    if (c->nombre_points < 2) {
        return;
    }
    CGContextBeginPath(ctx);
    CGContextMoveToPoint(ctx, c->points[0].x, c->points[0].y);
    for (size_t i = 1; i < c->nombre_points; i++) {
        CGContextAddLineToPoint(ctx, c->points[i].x, c->points[i].y);
    }
    if (c->remplir) {
        CGContextClosePath(ctx);
        appliquer_couleur(ctx, c->couleur, false);
        CGContextFillPath(ctx);
    } else {
        appliquer_couleur(ctx, c->couleur, true);
        CGContextSetLineWidth(ctx, c->bord > 0 ? c->bord : 1);
        CGContextSetLineJoin(ctx, kCGLineJoinRound);
        CGContextSetLineCap(ctx, kCGLineCapRound);
        CGContextStrokePath(ctx);
    }
}

static void dessiner_degrade_cg(PageRenduCg *rendu, const PageCommande *c)
{
    CGContextRef ctx = rendu->contexte;
    CGColorRef a = couleur_cg(c->couleur);
    CGColorRef b = couleur_cg(c->couleur2);
    CFArrayRef couleurs;
    CGGradientRef degrade;
    CGPathRef chemin;
    double angle = c->angle * M_PI / 180.0;
    double dx = cos(angle);
    double dy = sin(angle);

    if (a == NULL || b == NULL) {
        if (a != NULL) CGColorRelease(a);
        if (b != NULL) CGColorRelease(b);
        return;
    }
    {
        CGColorRef tableau[2] = {a, b};
        couleurs = CFArrayCreate(NULL, (const void **)tableau, 2,
                                 &kCFTypeArrayCallBacks);
    }
    degrade = CGGradientCreateWithColors(CGColorSpaceCreateDeviceRGB(), couleurs,
                                         NULL);
    chemin = chemin_rect(c->x, c->y, c->largeur, c->hauteur, c->rayon);
    CGContextSaveGState(ctx);
    CGContextAddPath(ctx, chemin);
    CGContextClip(ctx);
    if (degrade != NULL) {
        CGContextDrawLinearGradient(
            ctx, degrade,
            CGPointMake(c->x - dx * c->largeur / 2, c->y - dy * c->hauteur / 2),
            CGPointMake(c->x + c->largeur / 2 + dx * c->largeur / 2,
                        c->y + c->hauteur / 2 + dy * c->hauteur / 2),
            0);
    }
    CGContextRestoreGState(ctx);
    if (degrade != NULL) CGGradientRelease(degrade);
    CGPathRelease(chemin);
    CFRelease(couleurs);
    CGColorRelease(a);
    CGColorRelease(b);
}

void page_cg_executer_decale(PageRenduCg *rendu, const PageListeDessin *liste,
                             double dx, double dy, double sale_x, double sale_y,
                             double sale_largeur, double sale_hauteur)
{
    CGContextRef ctx = rendu->contexte;
    int clips = 0;

    CGContextSaveGState(ctx);
    CGContextTranslateCTM(ctx, dx, dy);
    if (sale_largeur > 0 && sale_hauteur > 0) {
        CGContextClipToRect(ctx, CGRectMake(sale_x - dx, sale_y - dy,
                                            sale_largeur, sale_hauteur));
    }
    for (size_t i = 0; i < liste->nombre; i++) {
        const PageCommande *c = &liste->commandes[i];

        if (c->type == PAGE_DESSIN_CLIP) {
            if (clips < 64) {
                CGContextSaveGState(ctx);
                CGContextClipToRect(ctx, CGRectMake(c->x, c->y, c->largeur,
                                                    c->hauteur));
                clips++;
            }
            continue;
        }
        if (c->type == PAGE_DESSIN_FIN_CLIP) {
            if (clips > 0) {
                CGContextRestoreGState(ctx);
                clips--;
            }
            continue;
        }
        CGContextSaveGState(ctx);
        if (c->opacite < 1) {
            CGContextSetAlpha(ctx, c->opacite);
        }
        switch (c->type) {
        case PAGE_DESSIN_RECT:
        case PAGE_DESSIN_RECT_ARRONDI:
            dessiner_rect_cg(rendu, c);
            break;
        case PAGE_DESSIN_CERCLE:
            dessiner_cercle_cg(rendu, c);
            break;
        case PAGE_DESSIN_LIGNE:
        case PAGE_DESSIN_CHEMIN:
            dessiner_chemin_cg(rendu, c);
            break;
        case PAGE_DESSIN_TEXTE:
            dessiner_texte_cg(rendu, c);
            break;
        case PAGE_DESSIN_DEGRADE:
            dessiner_degrade_cg(rendu, c);
            break;
        case PAGE_DESSIN_IMAGE:
            break;
        case PAGE_DESSIN_CLIP:
        case PAGE_DESSIN_FIN_CLIP:
        case PAGE_DESSIN_OPACITE:
        case PAGE_DESSIN_FIN_OPACITE:
            break;
        }
        CGContextRestoreGState(ctx);
    }
    while (clips > 0) {
        CGContextRestoreGState(ctx);
        clips--;
    }
    CGContextRestoreGState(ctx);
}

void page_cg_executer(PageRenduCg *rendu, const PageListeDessin *liste,
                      double sale_x, double sale_y, double sale_largeur,
                      double sale_hauteur)
{
    CGContextRef ctx = rendu->contexte;
    int clips = 0;

    CGContextSaveGState(ctx);
    if (sale_largeur > 0 && sale_hauteur > 0) {
        CGContextClipToRect(ctx, CGRectMake(sale_x, sale_y, sale_largeur,
                                            sale_hauteur));
    }
    for (size_t i = 0; i < liste->nombre; i++) {
        const PageCommande *c = &liste->commandes[i];

        if (c->type == PAGE_DESSIN_CLIP) {
            if (clips < 64) {
                CGContextSaveGState(ctx);
                CGContextClipToRect(ctx, CGRectMake(c->x, c->y, c->largeur,
                                                    c->hauteur));
                clips++;
            }
            continue;
        }
        if (c->type == PAGE_DESSIN_FIN_CLIP) {
            if (clips > 0) {
                CGContextRestoreGState(ctx);
                clips--;
            }
            continue;
        }
        CGContextSaveGState(ctx);
        if (c->opacite < 1) {
            CGContextSetAlpha(ctx, c->opacite);
        }
        switch (c->type) {
        case PAGE_DESSIN_RECT:
        case PAGE_DESSIN_RECT_ARRONDI:
            dessiner_rect_cg(rendu, c);
            break;
        case PAGE_DESSIN_CERCLE:
            dessiner_cercle_cg(rendu, c);
            break;
        case PAGE_DESSIN_LIGNE:
        case PAGE_DESSIN_CHEMIN:
            dessiner_chemin_cg(rendu, c);
            break;
        case PAGE_DESSIN_TEXTE:
            dessiner_texte_cg(rendu, c);
            break;
        case PAGE_DESSIN_DEGRADE:
            dessiner_degrade_cg(rendu, c);
            break;
        case PAGE_DESSIN_IMAGE:
            break;
        case PAGE_DESSIN_CLIP:
        case PAGE_DESSIN_FIN_CLIP:
        case PAGE_DESSIN_OPACITE:
        case PAGE_DESSIN_FIN_OPACITE:
            break;
        }
        CGContextRestoreGState(ctx);
    }
    while (clips > 0) {
        CGContextRestoreGState(ctx);
        clips--;
    }
    CGContextRestoreGState(ctx);
}

/* ------------------------------------------------------------------
 * Cycle de vie
 * ------------------------------------------------------------------ */
PageRenduCg *page_cg_creer(double largeur, double hauteur, double echelle)
{
    PageRenduCg *rendu = calloc(1, sizeof *rendu);
    size_t l;
    size_t h;
    CGColorSpaceRef espace;

    if (rendu == NULL) {
        return NULL;
    }
    if (echelle <= 0) {
        echelle = 1;
    }
    rendu->largeur = largeur;
    rendu->hauteur = hauteur;
    rendu->echelle = echelle;
    l = (size_t)(largeur * echelle + 0.5);
    h = (size_t)(hauteur * echelle + 0.5);
    espace = CGColorSpaceCreateDeviceRGB();
    rendu->contexte = CGBitmapContextCreate(NULL, l, h, 8, l * 4, espace,
                                            kCGImageAlphaPremultipliedLast |
                                            kCGBitmapByteOrder32Big);
    CGColorSpaceRelease(espace);
    if (rendu->contexte == NULL) {
        free(rendu);
        return NULL;
    }
    CGContextScaleCTM(rendu->contexte, echelle, echelle);
    CGContextTranslateCTM(rendu->contexte, 0, hauteur);
    CGContextScaleCTM(rendu->contexte, 1, -1);
    CGContextSetShouldAntialias(rendu->contexte, true);
    CGContextSetShouldSmoothFonts(rendu->contexte, true);
    CGContextSetInterpolationQuality(rendu->contexte, kCGInterpolationHigh);

    rendu->backend.contexte = rendu;
    rendu->backend.largeur_texte = metrique_largeur;
    rendu->backend.hauteur_ligne = metrique_hauteur;
    return rendu;
}

void page_cg_liberer(PageRenduCg *rendu)
{
    if (rendu == NULL) {
        return;
    }
    for (size_t i = 0; i < rendu->nombre_polices; i++) {
        free(rendu->polices[i].nom);
        if (rendu->polices[i].police != NULL) {
            CFRelease(rendu->polices[i].police);
        }
    }
    if (rendu->contexte != NULL) {
        CGContextRelease(rendu->contexte);
    }
    free(rendu);
}

const PageBackend *page_cg_backend(PageRenduCg *rendu)
{
    return &rendu->backend;
}

void *page_cg_contexte(PageRenduCg *rendu)
{
    return rendu->contexte;
}

double page_cg_echelle(PageRenduCg *rendu)
{
    return rendu->echelle;
}

void *page_cg_image(PageRenduCg *rendu)
{
    return CGBitmapContextCreateImage(rendu->contexte);
}

bool page_cg_ecrire_png(PageRenduCg *rendu, const char *chemin)
{
    CGImageRef image = CGBitmapContextCreateImage(rendu->contexte);
    CFStringRef chemin_cf;
    CFURLRef url;
    CGImageDestinationRef destination;
    bool ok;

    if (image == NULL) {
        return false;
    }
    chemin_cf = chaine_cf(chemin);
    if (chemin_cf == NULL) {
        CGImageRelease(image);
        return false;
    }
    url = CFURLCreateWithFileSystemPath(NULL, chemin_cf,
                                        kCFURLPOSIXPathStyle, false);
    CFRelease(chemin_cf);
    if (url == NULL) {
        CGImageRelease(image);
        return false;
    }
    destination = CGImageDestinationCreateWithURL(url, CFSTR("public.png"), 1, NULL);
    CFRelease(url);
    if (destination == NULL) {
        CGImageRelease(image);
        return false;
    }
    CGImageDestinationAddImage(destination, image, NULL);
    ok = CGImageDestinationFinalize(destination);
    CFRelease(destination);
    CGImageRelease(image);
    return ok;
}
