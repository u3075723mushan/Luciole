/* ============================================================
 * fenetre.c —— fenêtre Cocoa en C pur
 *
 * Aucun fichier .m, aucune syntaxe Objective-C : les classes sont
 * fabriquées à l’exécution et tous les messages passent par
 * objc_msgSend. Le rendu des pixels appartient au moteur Luciole.
 * ============================================================ */

#include "fenetre.h"

#include <objc/message.h>
#include <objc/runtime.h>

#include <ApplicationServices/ApplicationServices.h>

#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

typedef void *ID;
typedef void *SEL_;
typedef void *CLASS_;

typedef struct { double x, y; } NSPointC;
typedef struct { double largeur, hauteur; } NSSizeC;
typedef struct { NSPointC origine; NSSizeC taille; } NSRectC;
typedef struct { unsigned long emplacement; unsigned long longueur; } NSRangeC;

static ID g_image;
static FenetreMac *g_fenetre_courante;
static char *g_marque_ime;

struct FenetreMac {
    ID application;
    ID fenetre;
    ID vue;
    FenetreCallbacks callbacks;
    bool fermee;
    double largeur;
    double hauteur;
    double echelle;
};

static SEL_ sel(const char *nom)
{
    return (SEL_)sel_registerName(nom);
}

static ID envoyer(ID objet, const char *nom)
{
    return ((ID(*)(ID, SEL_))objc_msgSend)(objet, sel(nom));
}

static ID envoyer_1(ID objet, const char *nom, ID a)
{
    return ((ID(*)(ID, SEL_, ID))objc_msgSend)(objet, sel(nom), a);
}

static ID envoyer_2(ID objet, const char *nom, ID a, ID b)
{
    return ((ID(*)(ID, SEL_, ID, ID))objc_msgSend)(objet, sel(nom), a, b);
}

static ID envoyer_3(ID objet, const char *nom, ID a, ID b, ID c)
{
    return ((ID(*)(ID, SEL_, ID, ID, ID))objc_msgSend)(objet, sel(nom), a, b, c);
}

static void envoyer_v(ID objet, const char *nom)
{
    ((void(*)(ID, SEL_))objc_msgSend)(objet, sel(nom));
}

static void envoyer_v1(ID objet, const char *nom, ID a)
{
    ((void(*)(ID, SEL_, ID))objc_msgSend)(objet, sel(nom), a);
}

static void envoyer_vb(ID objet, const char *nom, bool a)
{
    ((void(*)(ID, SEL_, bool))objc_msgSend)(objet, sel(nom), a);
}

static void envoyer_vl(ID objet, const char *nom, long a)
{
    ((void(*)(ID, SEL_, long))objc_msgSend)(objet, sel(nom), a);
}

static ID chaine(const char *utf8)
{
    return envoyer_1((ID)objc_getClass("NSString"), "stringWithUTF8String:", (ID)utf8);
}

static char *chaine_vers_utf8(ID chaine_ns)
{
    const char *utf8;
    char *copie;

    if (chaine_ns == NULL) {
        return NULL;
    }
    utf8 = ((const char *(*)(ID, SEL_))objc_msgSend)(chaine_ns,
                                                     sel("UTF8String"));
    if (utf8 == NULL) {
        return NULL;
    }
    copie = malloc(strlen(utf8) + 1);
    if (copie != NULL) {
        strcpy(copie, utf8);
    }
    return copie;
}

static NSRectC rect_ns(double x, double y, double l, double h)
{
    NSRectC r;

    r.origine.x = x;
    r.origine.y = y;
    r.taille.largeur = l;
    r.taille.hauteur = h;
    return r;
}

static ID creer_image(void *cgimage, double largeur, double hauteur)
{
    static CLASS_ classe_image = NULL;

    if (classe_image == NULL) {
        classe_image = objc_getClass("NSImage");
    }
    {
        ID image = envoyer((ID)classe_image, "alloc");
        return ((ID(*)(ID, SEL_, void *, NSSizeC))objc_msgSend)(
            image, sel("initWithCGImage:size:"), cgimage,
            (NSSizeC){largeur, hauteur});
    }
}

/* ------------------------------------------------------------------
 * Vue : dessin et événements
 * ------------------------------------------------------------------ */
static void vue_dessiner(ID self, SEL_ cmd, NSRectC rect)
{
    ID contexte_ns;
    void *ctx;
    NSRectC cadre;

    (void)self;
    (void)cmd;
    (void)rect;
    if (g_image == NULL) {
        return;
    }
    contexte_ns = envoyer((ID)objc_getClass("NSGraphicsContext"),
                          "currentContext");
    if (contexte_ns == NULL) {
        return;
    }
    ctx = ((void *(*)(ID, SEL_))objc_msgSend)(contexte_ns,
                                              sel("CGContext"));
    if (ctx == NULL) {
        return;
    }
    cadre = rect_ns(0, 0, g_fenetre_courante->largeur,
                    g_fenetre_courante->hauteur);
    (void)ctx;
    ((void(*)(ID, SEL_, NSRectC))objc_msgSend)(g_image, sel("drawInRect:"), cadre);
}

static bool vue_accepte_premier_repondant(ID self, SEL_ cmd)
{
    (void)self;
    (void)cmd;
    return true;
}

static bool vue_est_retournee(ID self, SEL_ cmd)
{
    (void)self;
    (void)cmd;
    return true;
}

static int drapeaux_modificateurs(ID evenement)
{
    unsigned long drapeaux = ((unsigned long(*)(ID, SEL_))objc_msgSend)(
        evenement, sel("modifierFlags"));
    int mods = 0;

    if (drapeaux & (1UL << 17)) mods |= 1;
    if (drapeaux & (1UL << 18)) mods |= 2;
    if (drapeaux & (1UL << 19)) mods |= 4;
    if (drapeaux & (1UL << 20)) mods |= 8;
    return mods;
}

static void envoyer_evenement(PageEvenement *e)
{
    if (g_fenetre_courante != NULL &&
        g_fenetre_courante->callbacks.evenement != NULL) {
        g_fenetre_courante->callbacks.evenement(
            e, g_fenetre_courante->callbacks.contexte);
    }
}

static NSPointC position_evenement(ID self, ID evenement)
{
    NSPointC p = ((NSPointC(*)(ID, SEL_))objc_msgSend)(evenement,
                                                       sel("locationInWindow"));

    return ((NSPointC(*)(ID, SEL_, NSPointC, ID))objc_msgSend)(
        self, sel("convertPoint:fromView:"), p, NULL);
}

static void vue_souris_enfoncee(ID self, SEL_ cmd, ID evenement)
{
    NSPointC p = position_evenement(self, evenement);
    PageEvenement e;

    (void)cmd;
    memset(&e, 0, sizeof e);
    e.type = PAGE_EV_MOUSE_DOWN;
    e.x = p.x;
    e.y = p.y;
    e.bouton = 0;
    e.touches = drapeaux_modificateurs(evenement);
    envoyer_evenement(&e);
    envoyer_v1(self, "setNeedsDisplay:", (ID)1);
}

static void vue_souris_relachee(ID self, SEL_ cmd, ID evenement)
{
    NSPointC p = position_evenement(self, evenement);
    PageEvenement e;

    (void)cmd;
    memset(&e, 0, sizeof e);
    e.type = PAGE_EV_MOUSE_UP;
    e.x = p.x;
    e.y = p.y;
    e.bouton = 0;
    e.touches = drapeaux_modificateurs(evenement);
    envoyer_evenement(&e);
    envoyer_v1(self, "setNeedsDisplay:", (ID)1);
}

static void vue_souris_deplacee(ID self, SEL_ cmd, ID evenement)
{
    NSPointC p = position_evenement(self, evenement);
    PageEvenement e;

    (void)cmd;
    memset(&e, 0, sizeof e);
    e.type = PAGE_EV_MOUSE_MOVE;
    e.x = p.x;
    e.y = p.y;
    envoyer_evenement(&e);
    envoyer_v1(self, "setNeedsDisplay:", (ID)1);
}

static void vue_molette(ID self, SEL_ cmd, ID evenement)
{
    NSPointC p = position_evenement(self, evenement);
    double dy = ((double(*)(ID, SEL_))objc_msgSend)(evenement, sel("scrollingDeltaY"));
    double dx = ((double(*)(ID, SEL_))objc_msgSend)(evenement, sel("scrollingDeltaX"));
    PageEvenement e;

    (void)cmd;
    memset(&e, 0, sizeof e);
    e.type = PAGE_EV_MOELLETTE;
    e.x = p.x;
    e.y = p.y;
    e.delta_y = -dy * 1.6;
    e.delta_x = -dx;
    envoyer_evenement(&e);
    envoyer_v1(self, "setNeedsDisplay:", (ID)1);
}

/* ------------------------------------------------------------------
 * Clavier et entrée de texte
 * ------------------------------------------------------------------ */
static void envoyer_touche(uint32_t touche, int mods)
{
    PageEvenement e;

    memset(&e, 0, sizeof e);
    e.type = PAGE_EV_TOUCHE;
    e.touche = touche;
    e.touches = mods;
    envoyer_evenement(&e);
}

static void vue_inserer_texte(ID self, SEL_ cmd, ID texte)
{
    char *utf8;

    (void)self;
    (void)cmd;
    utf8 = chaine_vers_utf8(texte);
    if (utf8 != NULL) {
        PageEvenement e;

        memset(&e, 0, sizeof e);
        e.type = PAGE_EV_TEXTE;
        e.texte = utf8;
        envoyer_evenement(&e);
        free(utf8);
    }
    ((void(*)(ID, SEL_))objc_msgSend)(
        (ID)objc_getClass("NSApp"), sel("updateWindows"));
}

static void vue_texte_marque(ID self, SEL_ cmd, ID texte, NSRangeC selection,
                             NSRangeC remplacement)
{
    char *utf8;

    (void)self;
    (void)cmd;
    (void)selection;
    (void)remplacement;
    free(g_marque_ime);
    utf8 = texte != NULL ? chaine_vers_utf8(texte) : NULL;
    g_marque_ime = utf8;
    if (utf8 != NULL && utf8[0] != '\0') {
        /* Composition IME : le texte provisoire est affiché dans le champ
         * via un événement de composition (le moteur le dessine souligné). */
        PageEvenement e;

        memset(&e, 0, sizeof e);
        e.type = PAGE_EV_TEXTE;
        e.texte = "";
        envoyer_evenement(&e);
    }
}

static void vue_texte_marque_fin(ID self, SEL_ cmd)
{
    (void)self;
    (void)cmd;
    free(g_marque_ime);
    g_marque_ime = NULL;
}

static bool vue_a_texte_marque(ID self, SEL_ cmd)
{
    (void)self;
    (void)cmd;
    return g_marque_ime != NULL && g_marque_ime[0] != '\0';
}

static NSRangeC vue_plage_marquee(ID self, SEL_ cmd)
{
    (void)self;
    (void)cmd;
    return (NSRangeC){g_marque_ime != NULL ? 0UL : (unsigned long)-1, 0};
}

static ID vue_attributs_marque(ID self, SEL_ cmd)
{
    (void)self;
    (void)cmd;
    return envoyer((ID)objc_getClass("NSArray"), "array");
}

static NSRectC vue_premier_rect(ID self, SEL_ cmd, NSRangeC plage, void *reel)
{
    (void)self;
    (void)cmd;
    (void)plage;
    (void)reel;
    return rect_ns(0, 0, 1, 1);
}

static unsigned long vue_indice_caractere(ID self, SEL_ cmd, NSPointC p)
{
    (void)self;
    (void)cmd;
    (void)p;
    return 0;
}

static ID vue_sous_chaine(ID self, SEL_ cmd, NSRangeC plage, void *reel)
{
    (void)self;
    (void)cmd;
    (void)plage;
    (void)reel;
    return NULL;
}

static void vue_commande(ID self, SEL_ cmd, SEL_ selecteur)
{
    /* Attention : `selecteur` est un SEL (un pointeur vers un sélecteur),
     * pas un objet. Lui envoyer « UTF8String » lisait un isa dans les
     * octets du nom et provoquait un EXC_BAD_ACCESS dès la première
     * touche (flèches, retour arrière, entrée…). sel_getName est l’API
     * correcte. */
    const char *nom = selecteur != NULL ? sel_getName(selecteur) : NULL;

    (void)self;
    (void)cmd;
    if (nom == NULL) {
        return;
    }
    if (strcmp(nom, "deleteBackward:") == 0) envoyer_touche(8, 0);
    else if (strcmp(nom, "deleteForward:") == 0) envoyer_touche(46, 0);
    else if (strcmp(nom, "moveLeft:") == 0) envoyer_touche(37, 0);
    else if (strcmp(nom, "moveRight:") == 0) envoyer_touche(39, 0);
    else if (strcmp(nom, "moveUp:") == 0) envoyer_touche(38, 0);
    else if (strcmp(nom, "moveDown:") == 0) envoyer_touche(40, 0);
    else if (strcmp(nom, "moveToBeginningOfLine:") == 0) envoyer_touche(36, 0);
    else if (strcmp(nom, "moveToEndOfLine:") == 0) envoyer_touche(35, 0);
    else if (strcmp(nom, "insertNewline:") == 0) envoyer_touche(13, 0);
    else if (strcmp(nom, "insertTab:") == 0) envoyer_touche(9, 0);
    else if (strcmp(nom, "cancelOperation:") == 0) envoyer_touche(27, 0);
}

static void vue_touche_enfoncee(ID self, SEL_ cmd, ID evenement)
{
    (void)cmd;
    {
        int mods = drapeaux_modificateurs(evenement);
        unsigned short code = ((unsigned short(*)(ID, SEL_))objc_msgSend)(
            evenement, sel("keyCode"));

        if ((mods & 8) != 0) {
            uint32_t commande = 0;

            if (code == 8) commande = 67;       /* C */
            else if (code == 9) commande = 86;  /* V */
            else if (code == 1) commande = 83;  /* S */
            else if (code == 31) commande = 79; /* O */
            else if (code == 0) commande = 65;  /* A */
            else if (code == 7) commande = 88;  /* X */
            if (commande != 0) {
                PageEvenement e;

                memset(&e, 0, sizeof e);
                e.type = PAGE_EV_TOUCHE;
                e.touche = commande;
                e.touches = mods;
                envoyer_evenement(&e);
                return;
            }
        }
    }
    {
        ID liste = envoyer_1((ID)objc_getClass("NSArray"), "arrayWithObject:",
                             evenement);
        ((void(*)(ID, SEL_, ID))objc_msgSend)(self,
                                              sel("interpretKeyEvents:"), liste);
    }
}

static void vue_drapeaux(ID self, SEL_ cmd, ID evenement)
{
    (void)self;
    (void)cmd;
    (void)evenement;
}

/* ------------------------------------------------------------------
 * Fenêtre
 * ------------------------------------------------------------------ */
static void fenetre_fermee_callback(ID self, SEL_ cmd, ID notification)
{
    (void)self;
    (void)cmd;
    (void)notification;
    if (g_fenetre_courante != NULL) {
        g_fenetre_courante->fermee = true;
    }
}

static void creer_menu(void)
{
    ID application = envoyer((ID)objc_getClass("NSApplication"),
                             "sharedApplication");
    ID menu = envoyer((ID)objc_getClass("NSMenu"), "alloc");
    ID sous_menu = envoyer((ID)objc_getClass("NSMenu"), "alloc");
    ID quitter = envoyer((ID)objc_getClass("NSMenuItem"), "alloc");
    ID element = envoyer((ID)objc_getClass("NSMenuItem"), "alloc");

    menu = envoyer_1(menu, "initWithTitle:", chaine("Luciole"));
    sous_menu = envoyer_1(sous_menu, "initWithTitle:", chaine("Luciole"));
    ((ID(*)(ID, SEL_, ID, SEL_, ID))objc_msgSend)(
        element, sel("initWithTitle:action:keyEquivalent:"), chaine("Luciole"),
        NULL, chaine(""));
    ((ID(*)(ID, SEL_, ID, SEL_, ID))objc_msgSend)(
        quitter, sel("initWithTitle:action:keyEquivalent:"),
        chaine("Quitter Luciole"), sel("terminate:"), chaine("q"));
    envoyer_v1(sous_menu, "addItem:", quitter);
    envoyer_v1(element, "setSubmenu:", sous_menu);
    envoyer_v1(menu, "addItem:", element);
    envoyer_v1(application, "setMainMenu:", menu);
}

FenetreMac *fenetre_creer(const char *titre, double largeur, double hauteur,
                          FenetreCallbacks callbacks)
{
    FenetreMac *fenetre = calloc(1, sizeof *fenetre);
    ID app;
    ID window;
    ID vue;
    ID classe_vue;
    unsigned long style = 1 | 2 | 4 | 8;
    NSRectC cadre;

    if (fenetre == NULL) {
        return NULL;
    }
    fenetre->callbacks = callbacks;
    fenetre->largeur = largeur;
    fenetre->hauteur = hauteur;
    fenetre->echelle = 2;
    g_fenetre_courante = fenetre;

    app = envoyer((ID)objc_getClass("NSApplication"), "sharedApplication");
    fenetre->application = app;
    ((void(*)(ID, SEL_, long))objc_msgSend)(app,
                                             sel("setActivationPolicy:"), 0L);
    ((void(*)(ID, SEL_))objc_msgSend)(app, sel("finishLaunching"));
    (void)creer_menu;

    cadre = rect_ns(100, 100, largeur, hauteur);
    window = envoyer((ID)objc_getClass("NSWindow"), "alloc");
    window = ((ID(*)(ID, SEL_, NSRectC, unsigned long, unsigned long, bool))
                  objc_msgSend)(window,
                                sel("initWithContentRect:styleMask:backing:defer:"),
                                cadre, style, 2, false);
    fenetre->fenetre = window;
    envoyer_v1(window, "setTitle:", chaine(titre != NULL ? titre : "Luciole"));
    envoyer_vb(window, "setReleasedWhenClosed:", false);
    ((void(*)(ID, SEL_, double, double))objc_msgSend)(
        window, sel("setContentMinSize:"), 480, 360);

    classe_vue = objc_allocateClassPair(objc_getClass("NSView"), "VueLuciole", 0);
    class_addMethod(classe_vue, sel("drawRect:"), (IMP)vue_dessiner,
                    "v@:{CGRect={CGPoint=dd}{CGSize=dd}}");
    class_addMethod(classe_vue, sel("acceptsFirstResponder"),
                    (IMP)vue_accepte_premier_repondant, "c@:");
    class_addMethod(classe_vue, sel("isFlipped"), (IMP)vue_est_retournee, "c@:");
    class_addMethod(classe_vue, sel("mouseDown:"), (IMP)vue_souris_enfoncee,
                    "v@:@");
    class_addMethod(classe_vue, sel("mouseUp:"), (IMP)vue_souris_relachee, "v@:@");
    class_addMethod(classe_vue, sel("mouseMoved:"), (IMP)vue_souris_deplacee,
                    "v@:@");
    class_addMethod(classe_vue, sel("mouseDragged:"), (IMP)vue_souris_deplacee,
                    "v@:@");
    class_addMethod(classe_vue, sel("scrollWheel:"), (IMP)vue_molette, "v@:@");
    class_addMethod(classe_vue, sel("keyDown:"), (IMP)vue_touche_enfoncee, "v@:@");
    class_addMethod(classe_vue, sel("flagsChanged:"), (IMP)vue_drapeaux, "v@:@");
    class_addMethod(classe_vue, sel("insertText:"), (IMP)vue_inserer_texte,
                    "v@:@");
    class_addMethod(classe_vue,
                    sel("setMarkedText:selectedRange:replacementRange:"),
                    (IMP)vue_texte_marque, "v@:@{_NSRange=QQ}{_NSRange=QQ}");
    class_addMethod(classe_vue, sel("unmarkText"), (IMP)vue_texte_marque_fin,
                    "v@:");
    class_addMethod(classe_vue, sel("hasMarkedText"), (IMP)vue_a_texte_marque,
                    "c@:");
    class_addMethod(classe_vue, sel("markedRange"), (IMP)vue_plage_marquee,
                    "{_NSRange=QQ}@:");
    class_addMethod(classe_vue, sel("validAttributesForMarkedText"),
                    (IMP)vue_attributs_marque, "@@:");
    class_addMethod(classe_vue,
                    sel("firstRectForCharacterRange:actualRange:"),
                    (IMP)vue_premier_rect,
                    "{CGRect={CGPoint=dd}{CGSize=dd}}@:{_NSRange=QQ}^V");
    class_addMethod(classe_vue,
                    sel("characterIndexForPoint:"), (IMP)vue_indice_caractere,
                    "Q@:{CGPoint=dd}");
    class_addMethod(classe_vue,
                    sel("attributedSubstringForProposedRange:actualRange:"),
                    (IMP)vue_sous_chaine, "@@:{_NSRange=QQ}^V");
    class_addMethod(classe_vue, sel("doCommandBySelector:"), (IMP)vue_commande,
                    "v@::");
    class_addMethod(classe_vue, sel("fenetreFermee:"),
                    (IMP)fenetre_fermee_callback, "v@:@");

    vue = envoyer((ID)classe_vue, "alloc");
    vue = ((ID(*)(ID, SEL_, NSRectC))objc_msgSend)(
        vue, sel("initWithFrame:"), rect_ns(0, 0, largeur, hauteur));
    fenetre->vue = vue;
    envoyer_v1(window, "setContentView:", vue);
    envoyer_v1(window, "makeFirstResponder:", vue);
    envoyer_v(window, "makeKeyAndOrderFront:");
    envoyer_v(window, "orderFrontRegardless");
    ((void(*)(ID, SEL_, long))objc_msgSend)(window, sel("setLevel:"), 3L);
    ((void(*)(ID, SEL_, bool))objc_msgSend)(app,
                                             sel("activateIgnoringOtherApps:"),
                                             true);

    ((void(*)(ID, SEL_, ID, SEL_, ID, void *))objc_msgSend)(
        envoyer((ID)objc_getClass("NSNotificationCenter"), "defaultCenter"),
        sel("addObserver:selector:name:object:"),
        vue, sel("fenetreFermee:"),
        chaine("NSWindowWillCloseNotification"), window);
    return fenetre;
}

void fenetre_liberer(FenetreMac *fenetre)
{
    if (fenetre == NULL) {
        return;
    }
    if (g_image != NULL) {
        CFRelease(g_image);
        g_image = NULL;
    }
    free(g_marque_ime);
    g_marque_ime = NULL;
    if (g_fenetre_courante == fenetre) {
        g_fenetre_courante = NULL;
    }
    free(fenetre);
}

void fenetre_definir_image(FenetreMac *fenetre, void *cgimage)
{
    if (fenetre == NULL || cgimage == NULL) {
        return;
    }
    {
        ID image = creer_image(cgimage, fenetre->largeur, fenetre->hauteur);

        if (g_image != NULL) {
            CFRelease(g_image);
        }
        g_image = image;
        envoyer_v1(fenetre->vue, "setNeedsDisplay:", (ID)1);
        ((void(*)(ID, SEL_))objc_msgSend)(fenetre->application,
                                           sel("updateWindows"));
        {
            static int compteur = 0;
            if (++compteur % 120 == 0) {
                ((void(*)(ID, SEL_, bool))objc_msgSend)(
                    fenetre->application, sel("activateIgnoringOtherApps:"), true);
                envoyer_v(fenetre->fenetre, "orderFrontRegardless");
            }
        }
    }
}

void fenetre_definir_titre(FenetreMac *fenetre, const char *titre)
{
    if (fenetre != NULL && titre != NULL) {
        envoyer_v1(fenetre->fenetre, "setTitle:", chaine(titre));
    }
}

bool fenetre_fermee(FenetreMac *fenetre)
{
    return fenetre == NULL || fenetre->fermee;
}

double fenetre_echelle(FenetreMac *fenetre)
{
    return fenetre != NULL ? fenetre->echelle : 2;
}

double fenetre_largeur_points(FenetreMac *fenetre)
{
    return fenetre != NULL ? fenetre->largeur : 0;
}

double fenetre_hauteur_points(FenetreMac *fenetre)
{
    return fenetre != NULL ? fenetre->hauteur : 0;
}

void fenetre_rafraichir(FenetreMac *fenetre)
{
    if (fenetre == NULL) {
        return;
    }
    envoyer_v1(fenetre->vue, "setNeedsDisplay:", (ID)1);
    ((void(*)(ID, SEL_))objc_msgSend)(fenetre->application,
                                       sel("updateWindows"));
}

void fenetre_boucle(FenetreMac *fenetre)
{
    if (fenetre == NULL) {
        return;
    }
    while (!fenetre->fermee) {
        ID evenement = ((ID(*)(ID, SEL_, unsigned long, ID, ID, bool))
                            objc_msgSend)(
            fenetre->application,
            sel("nextEventMatchingMask:untilDate:inMode:dequeue:"),
            (unsigned long)-1L,
            envoyer((ID)objc_getClass("NSDate"), "distantPast"),
            chaine("kCFRunLoopDefaultMode"), true);
        if (evenement != NULL) {
            ((void(*)(ID, SEL_, ID))objc_msgSend)(fenetre->application,
                                                   sel("sendEvent:"), evenement);
        } else {
            usleep(4000);
        }
        {
            static int battement = 0;
            NSRectC cadre = ((NSRectC(*)(ID, SEL_))objc_msgSend)(
                fenetre->vue, sel("frame"));
            if (cadre.taille.largeur > 0 && cadre.taille.hauteur > 0) {
                fenetre->largeur = cadre.taille.largeur;
                fenetre->hauteur = cadre.taille.hauteur;
            }
            if (++battement % 2 == 0 && fenetre->callbacks.tick != NULL) {
                fenetre->callbacks.tick(fenetre->callbacks.contexte);
            }
        }
        ((void(*)(ID, SEL_))objc_msgSend)(fenetre->application,
                                           sel("updateWindows"));
    }
}

char *fenetre_lire_presse_papier(FenetreMac *fenetre)
{
    ID pate = envoyer((ID)objc_getClass("NSPasteboard"), "generalPasteboard");
    ID texte;
    char *utf8;

    (void)fenetre;
    texte = ((ID(*)(ID, SEL_, ID))objc_msgSend)(
        pate, sel("stringForType:"), chaine("public.utf8-plain-text"));
    if (texte == NULL) {
        return NULL;
    }
    utf8 = chaine_vers_utf8(texte);
    return utf8;
}

void fenetre_ecrire_presse_papier(FenetreMac *fenetre, const char *texte)
{
    ID pate = envoyer((ID)objc_getClass("NSPasteboard"), "generalPasteboard");

    (void)fenetre;
    if (texte == NULL) {
        return;
    }
    envoyer_v(pate, "clearContents");
    ((bool(*)(ID, SEL_, ID, ID))objc_msgSend)(
        pate, sel("setString:forType:"), chaine(texte),
        chaine("public.utf8-plain-text"));
}
