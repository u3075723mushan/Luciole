/* ============================================================
 * lexeur.c —— 词法分析器
 *
 * 词法规则：
 *   - 标识符可含 Unicode 字母、数字、组合符与下划线；
 *   - 字符串用双引号，转义 \n \t \r \\ \" \#；
 *   - # 起单行注释；
 *   - 换行是独立记号（语句分隔），缩进无意义。
 * ============================================================ */

#include "lexeur.h"

#include <locale.h>
#include <stdlib.h>
#include <string.h>
#include <wctype.h>

typedef struct {
    const char *source;
    const char *fichier;
    size_t index;
    size_t longueur;
    int ligne;
    int colonne;
    ListeJetons *sortie;
} Lexeur;

static const struct {
    const char *mot;
    TypeJeton type;
} MOTS_CLES[] = {
    {"soit", J_SOIT},         {"variable", J_VARIABLE},
    {"si", J_SI},             {"alors", J_ALORS},
    {"sinon", J_SINON},       {"fin", J_FIN},
    {"tant", J_TANT},         {"que", J_QUE},
    {"pour", J_POUR},         {"chaque", J_CHAQUE},
    {"dans", J_DANS},         {"faire", J_FAIRE},
    {"fonction", J_FONCTION}, {"retourner", J_RETOURNER},
    {"et", J_ET},             {"ou", J_OU},
    {"non", J_NON},           {"vrai", J_VRAI},
    {"faux", J_FAUX},         {"rien", J_RIEN},
};

static Position position_courante(Lexeur *l)
{
    Position p;
    p.fichier = l->fichier;
    p.ligne = l->ligne;
    p.colonne = l->colonne;
    return p;
}

static char pic(Lexeur *l, size_t decalage)
{
    size_t i = l->index + decalage;
    return i < l->longueur ? l->source[i] : '\0';
}

/* 前进一个字节，同时维护行列（按 UTF-8 起始字节计列）。 */
static char avancer(Lexeur *l)
{
    char c = l->source[l->index];

    l->index++;
    if (c == '\n') {
        l->ligne++;
        l->colonne = 1;
    } else if (((unsigned char)c & 0xC0) != 0x80) {
        l->colonne++;
    }
    return c;
}

static bool ajouter_jeton(Lexeur *l, Jeton j)
{
    if (l->sortie->nombre == l->sortie->capacite) {
        size_t n = l->sortie->capacite == 0 ? 64 : l->sortie->capacite * 2;
        Jeton *nouveaux = realloc(l->sortie->jetons, n * sizeof *nouveaux);
        if (nouveaux == NULL) {
            erreur_signaler(ERREUR_MEMOIRE, j.position,
                            "Mémoire insuffisante pendant l’analyse lexicale.");
            return false;
        }
        l->sortie->jetons = nouveaux;
        l->sortie->capacite = n;
    }
    l->sortie->jetons[l->sortie->nombre++] = j;
    return true;
}

static bool ajouter_simple(Lexeur *l, TypeJeton type, Position pos)
{
    Jeton j;

    memset(&j, 0, sizeof j);
    j.type = type;
    j.position = pos;
    return ajouter_jeton(l, j);
}

/* ------------------------------------------------------------------
 * Classification Unicode des identifiants
 *
 * Les catégories sont demandées à la bibliothèque C (iswalpha/iswdigit)
 * après bascule de la locale en UTF-8. Si aucune locale UTF-8 n’est
 * disponible, on retombe sur une règle permissive mais sûre : tout
 * caractère non ASCII est accepté sauf les blocs de ponctuation et de
 * symboles les plus courants.
 * ------------------------------------------------------------------ */
static bool g_locale_essayee = false;
static bool g_locale_unicode = false;

static void preparer_locale(void)
{
    static const char *candidats[] = {
        "C.UTF-8", "en_US.UTF-8", "UTF-8", "fr_FR.UTF-8", NULL
    };

    if (g_locale_essayee) {
        return;
    }
    g_locale_essayee = true;

    if (setlocale(LC_CTYPE, "") != NULL && iswalpha((wint_t)0x00E9)) {
        g_locale_unicode = true;
        return;
    }
    for (size_t i = 0; candidats[i] != NULL; i++) {
        if (setlocale(LC_CTYPE, candidats[i]) != NULL &&
            iswalpha((wint_t)0x00E9)) {
            g_locale_unicode = true;
            return;
        }
    }
}

static bool est_marque_combinee(uint32_t cp)
{
    return (cp >= 0x0300 && cp <= 0x036F) ||
           (cp >= 0x1AB0 && cp <= 0x1AFF) ||
           (cp >= 0x1DC0 && cp <= 0x1DFF) ||
           (cp >= 0x20D0 && cp <= 0x20FF) ||
           (cp >= 0xFE20 && cp <= 0xFE2F);
}

static bool est_lettre_unicode(uint32_t cp)
{
    if (cp < 0x80) {
        return (cp >= 'a' && cp <= 'z') || (cp >= 'A' && cp <= 'Z');
    }
    if (cp == 0xFFFD) {
        return false;
    }

    preparer_locale();
    if (g_locale_unicode) {
        return iswalpha((wint_t)cp) != 0;
    }

    /* Repli sans locale UTF-8 : refuser les blocs de ponctuation,
     * symboles, espaces et émojis les plus courants. */
    if ((cp >= 0x00A0 && cp <= 0x00BF) ||
        (cp >= 0x2000 && cp <= 0x206F) ||
        (cp >= 0x20A0 && cp <= 0x20CF) ||
        (cp >= 0x2190 && cp <= 0x2BFF) ||
        (cp >= 0x3000 && cp <= 0x303F) ||
        (cp >= 0xFE30 && cp <= 0xFE6F) ||
        (cp >= 0xFF00 && cp <= 0xFF65) ||
        (cp >= 0x1F000 && cp <= 0x1FAFF)) {
        return false;
    }
    return true;
}

static bool est_chiffre_unicode(uint32_t cp)
{
    if (cp < 0x80) {
        return cp >= '0' && cp <= '9';
    }
    if (cp == 0xFFFD) {
        return false;
    }
    preparer_locale();
    if (g_locale_unicode) {
        return iswdigit((wint_t)cp) != 0;
    }
    return false;
}

/* 判断是否为标识符起始字符：Unicode 字母或下划线。 */
static bool commence_identifiant(const char *s, size_t *avance)
{
    unsigned char c = (unsigned char)s[0];
    uint32_t cp;
    size_t taille = 0;

    if (c == '_') {
        *avance = 1;
        return true;
    }
    if (c < 0x80) {
        *avance = 1;
        return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
    }

    cp = utf8_decoder(s, &taille);
    if (taille == 0 || est_marque_combinee(cp) || !est_lettre_unicode(cp)) {
        return false;
    }
    *avance = taille;
    return true;
}

static bool continue_identifiant(const char *s, size_t *avance)
{
    unsigned char c = (unsigned char)s[0];
    uint32_t cp;
    size_t taille = 0;

    if (c == '_') {
        *avance = 1;
        return true;
    }
    if (c < 0x80) {
        *avance = 1;
        return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
               (c >= '0' && c <= '9');
    }

    cp = utf8_decoder(s, &taille);
    if (taille == 0) {
        return false;
    }
    if (!(est_lettre_unicode(cp) || est_chiffre_unicode(cp) ||
          est_marque_combinee(cp))) {
        return false;
    }
    *avance = taille;
    return true;
}


static bool est_chiffre(char c)
{
    return c >= '0' && c <= '9';
}

static void sauter_commentaire(Lexeur *l)
{
    while (l->index < l->longueur && pic(l, 0) != '\n') {
        avancer(l);
    }
}

static bool lire_chaine(Lexeur *l)
{
    Position pos = position_courante(l);
    size_t debut = l->index;
    char *tampon = malloc(l->longueur - l->index + 1);
    size_t n = 0;

    if (tampon == NULL) {
        erreur_signaler(ERREUR_MEMOIRE, pos, "Mémoire insuffisante.");
        return false;
    }

    avancer(l); /* guillemet ouvrant */

    for (;;) {
        char c;

        if (l->index >= l->longueur) {
            free(tampon);
            erreur_signaler(ERREUR_LEXICALE, pos,
                            "La chaîne de caractères n’est pas terminée : il manque "
                            "un guillemet fermant « \" ».");
            return false;
        }

        c = pic(l, 0);
        if (c == '\n') {
            free(tampon);
            erreur_signaler(ERREUR_LEXICALE, pos,
                            "Une chaîne ne peut pas contenir de saut de ligne. "
                            "Fermez-la avec « \" » ou utilisez « \\n ».");
            return false;
        }
        if (c == '"') {
            avancer(l);
            break;
        }
        if (c == '\\') {
            Position pe = position_courante(l);
            char code;

            avancer(l);
            if (l->index >= l->longueur) {
                free(tampon);
                erreur_signaler(ERREUR_LEXICALE, pe,
                                "La séquence d’échappement est incomplète.");
                return false;
            }
            code = avancer(l);
            switch (code) {
            case 'n':  tampon[n++] = '\n'; break;
            case 't':  tampon[n++] = '\t'; break;
            case 'r':  tampon[n++] = '\r'; break;
            case '\\': tampon[n++] = '\\'; break;
            case '"':  tampon[n++] = '"';  break;
            case '#':  tampon[n++] = '#';  break;
            default:
                free(tampon);
                erreur_signaler(ERREUR_LEXICALE, pe,
                                "La séquence d’échappement « \\%c » n’est pas "
                                "reconnue. Séquences acceptées : \\n, \\t, \\r, "
                                "\\\\, \\\" et \\#.", code);
                return false;
            }
            continue;
        }
        tampon[n++] = avancer(l);
    }

    tampon[n] = '\0';
    {
        Jeton j;
        memset(&j, 0, sizeof j);
        j.type = J_CHAINE;
        j.texte = tampon;
        j.longueur = n;
        j.position = pos;
        (void)debut;
        if (!ajouter_jeton(l, j)) {
            free(tampon);
            return false;
        }
    }
    return true;
}

static bool lire_nombre(Lexeur *l)
{
    Position pos = position_courante(l);
    size_t debut = l->index;
    bool decimal = false;

    while (est_chiffre(pic(l, 0))) {
        avancer(l);
    }
    if (pic(l, 0) == '.' && est_chiffre(pic(l, 1))) {
        decimal = true;
        avancer(l);
        while (est_chiffre(pic(l, 0))) {
            avancer(l);
        }
    }
    if (pic(l, 0) == '.') {
        erreur_signaler(ERREUR_LEXICALE, position_courante(l),
                        "Le séparateur décimal doit être suivi d’au moins un chiffre.");
        return false;
    }
    {
        size_t taille = l->index - debut;
        char *texte = malloc(taille + 1);
        Jeton j;
        size_t avance = 0;

        if (texte == NULL) {
            erreur_signaler(ERREUR_MEMOIRE, pos, "Mémoire insuffisante.");
            return false;
        }
        memcpy(texte, l->source + debut, taille);
        texte[taille] = '\0';

        if (commence_identifiant(l->source + l->index, &avance)) {
            free(texte);
            erreur_signaler(ERREUR_LEXICALE, position_courante(l),
                            "Un nombre ne peut pas être immédiatement suivi d’une "
                            "lettre, d’un chiffre Unicode ou d’un souligné.");
            return false;
        }

        memset(&j, 0, sizeof j);
        j.type = decimal ? J_DECIMAL : J_ENTIER;
        j.texte = texte;
        j.longueur = taille;
        j.nombre = strtod(texte, NULL);
        j.entier = !decimal;
        j.position = pos;
        return ajouter_jeton(l, j);
    }
}

static bool lire_identifiant(Lexeur *l)
{
    Position pos = position_courante(l);
    size_t debut = l->index;
    size_t avance = 0;
    Jeton j;

    /* Le premier caractère peut occuper plusieurs octets : on avance de
     * la longueur UTF-8 complète, jamais d’un seul octet. */
    if (!commence_identifiant(l->source + l->index, &avance)) {
        return false;
    }
    for (size_t i = 0; i < avance; i++) {
        avancer(l);
    }

    while (l->index < l->longueur &&
           continue_identifiant(l->source + l->index, &avance)) {
        for (size_t i = 0; i < avance; i++) {
            avancer(l);
        }
    }

    {
        size_t taille = l->index - debut;
        char *texte = malloc(taille + 1);
        TypeJeton type = J_IDENTIFIANT;

        if (texte == NULL) {
            erreur_signaler(ERREUR_MEMOIRE, pos, "Mémoire insuffisante.");
            return false;
        }
        memcpy(texte, l->source + debut, taille);
        texte[taille] = '\0';

        for (size_t i = 0; i < sizeof MOTS_CLES / sizeof MOTS_CLES[0]; i++) {
            if (strcmp(texte, MOTS_CLES[i].mot) == 0) {
                type = MOTS_CLES[i].type;
                break;
            }
        }

        memset(&j, 0, sizeof j);
        j.type = type;
        j.texte = texte;
        j.longueur = taille;
        j.position = pos;
        return ajouter_jeton(l, j);
    }
}

bool lexer_analyser(const char *source, const char *fichier, ListeJetons *sortie)
{
    Lexeur l;

    memset(&l, 0, sizeof l);
    l.source = source;
    l.fichier = fichier;
    l.longueur = strlen(source);
    l.ligne = 1;
    l.colonne = 1;
    l.sortie = sortie;
    memset(sortie, 0, sizeof *sortie);

    /* Un éventuel BOM UTF-8 ne fait pas partie du programme. */
    if (l.longueur >= 3 && (unsigned char)l.source[0] == 0xEF &&
        (unsigned char)l.source[1] == 0xBB &&
        (unsigned char)l.source[2] == 0xBF) {
        l.index = 3;
    }

    while (l.index < l.longueur) {
        char c = pic(&l, 0);
        Position pos = position_courante(&l);

        if (c == ' ' || c == '\t' || c == '\r' || c == '\f' || c == '\v') {
            avancer(&l);
            continue;
        }
        if (c == '\n') {
            avancer(&l);
            if (!ajouter_simple(&l, J_NOUVELLE_LIGNE, pos)) {
                return false;
            }
            continue;
        }
        if (c == '#') {
            sauter_commentaire(&l);
            continue;
        }
        if (c == '"') {
            if (!lire_chaine(&l)) {
                return false;
            }
            continue;
        }
        if (est_chiffre(c)) {
            if (!lire_nombre(&l)) {
                return false;
            }
            continue;
        }
        {
            size_t avance = 0;
            if (commence_identifiant(l.source + l.index, &avance)) {
                if (!lire_identifiant(&l)) {
                    return false;
                }
                continue;
            }
        }

        /* Opérateurs à deux caractères */
        if (c == '=' && pic(&l, 1) == '=') {
            avancer(&l); avancer(&l);
            if (!ajouter_simple(&l, J_EGALITE, pos)) return false;
            continue;
        }
        if (c == '!' && pic(&l, 1) == '=') {
            avancer(&l); avancer(&l);
            if (!ajouter_simple(&l, J_INEGALITE, pos)) return false;
            continue;
        }
        if (c == '<' && pic(&l, 1) == '=') {
            avancer(&l); avancer(&l);
            if (!ajouter_simple(&l, J_INFERIEUR_EGAL, pos)) return false;
            continue;
        }
        if (c == '>' && pic(&l, 1) == '=') {
            avancer(&l); avancer(&l);
            if (!ajouter_simple(&l, J_SUPERIEUR_EGAL, pos)) return false;
            continue;
        }
        if (c == '!') {
            avancer(&l);
            erreur_signaler(ERREUR_LEXICALE, pos,
                            "Le symbole « ! » est inconnu. Utilisez « non » pour la "
                            "négation et « != » pour la différence.");
            return false;
        }

        avancer(&l);
        switch (c) {
        case '+': if (!ajouter_simple(&l, J_PLUS, pos)) return false; break;
        case '-': if (!ajouter_simple(&l, J_MOINS, pos)) return false; break;
        case '*': if (!ajouter_simple(&l, J_ETOILE, pos)) return false; break;
        case '/': if (!ajouter_simple(&l, J_DIVISION, pos)) return false; break;
        case '=': if (!ajouter_simple(&l, J_AFFECTATION, pos)) return false; break;
        case '<': if (!ajouter_simple(&l, J_INFERIEUR, pos)) return false; break;
        case '>': if (!ajouter_simple(&l, J_SUPERIEUR, pos)) return false; break;
        case '(': if (!ajouter_simple(&l, J_PARENTHESE_GAUCHE, pos)) return false; break;
        case ')': if (!ajouter_simple(&l, J_PARENTHESE_DROITE, pos)) return false; break;
        case '[': if (!ajouter_simple(&l, J_CROCHET_GAUCHE, pos)) return false; break;
        case ']': if (!ajouter_simple(&l, J_CROCHET_DROIT, pos)) return false; break;
        case '{': if (!ajouter_simple(&l, J_ACCOLADE_GAUCHE, pos)) return false; break;
        case '}': if (!ajouter_simple(&l, J_ACCOLADE_DROITE, pos)) return false; break;
        case ':': if (!ajouter_simple(&l, J_DEUX_POINTS, pos)) return false; break;
        case ',': if (!ajouter_simple(&l, J_VIRGULE, pos)) return false; break;
        default: {
            size_t avance = 1;
            uint32_t cp = utf8_decoder(l.source + l.index - 1, &avance);
            erreur_signaler(ERREUR_LEXICALE, pos,
                            "Le caractère « %.*s » (U+%04X) n’est pas autorisé dans "
                            "le langage Luciole.", (int)avance,
                            l.source + l.index - 1, (unsigned)cp);
            return false;
        }
        }
    }

    return ajouter_simple(&l, J_FIN_FICHIER, position_courante(&l));
}

void lexer_liberer(ListeJetons *liste)
{
    if (liste == NULL) {
        return;
    }
    for (size_t i = 0; i < liste->nombre; i++) {
        free(liste->jetons[i].texte);
    }
    free(liste->jetons);
    liste->jetons = NULL;
    liste->nombre = 0;
    liste->capacite = 0;
}

const char *nom_jeton(const Jeton *j)
{
    static char tampon[160];

    switch (j->type) {
    case J_FIN_FICHIER: return "la fin du fichier";
    case J_NOUVELLE_LIGNE: return "un saut de ligne";
    case J_IDENTIFIANT:
        snprintf(tampon, sizeof tampon, "le nom « %s »", j->texte);
        return tampon;
    case J_ENTIER:
        snprintf(tampon, sizeof tampon, "le nombre entier « %s »", j->texte);
        return tampon;
    case J_DECIMAL:
        snprintf(tampon, sizeof tampon, "le nombre décimal « %s »", j->texte);
        return tampon;
    case J_CHAINE:
        snprintf(tampon, sizeof tampon, "la chaîne « %s »", j->texte);
        return tampon;
    case J_SOIT: case J_VARIABLE: case J_SI: case J_ALORS:
    case J_SINON: case J_FIN: case J_TANT: case J_QUE:
    case J_POUR: case J_CHAQUE: case J_DANS: case J_FAIRE:
    case J_FONCTION: case J_RETOURNER: case J_ET: case J_OU:
    case J_NON: case J_VRAI: case J_FAUX: case J_RIEN:
        snprintf(tampon, sizeof tampon, "le mot-clé « %s »", j->texte);
        return tampon;
    case J_PLUS: return "le symbole « + »";
    case J_MOINS: return "le symbole « - »";
    case J_ETOILE: return "le symbole « * »";
    case J_DIVISION: return "le symbole « / »";
    case J_AFFECTATION: return "le symbole « = »";
    case J_EGALITE: return "le symbole « == »";
    case J_INEGALITE: return "le symbole « != »";
    case J_INFERIEUR: return "le symbole « < »";
    case J_INFERIEUR_EGAL: return "le symbole « <= »";
    case J_SUPERIEUR: return "le symbole « > »";
    case J_SUPERIEUR_EGAL: return "le symbole « >= »";
    case J_PARENTHESE_GAUCHE: return "le symbole « ( »";
    case J_PARENTHESE_DROITE: return "le symbole « ) »";
    case J_CROCHET_GAUCHE: return "le symbole « [ »";
    case J_CROCHET_DROIT: return "le symbole « ] »";
    case J_ACCOLADE_GAUCHE: return "le symbole « { »";
    case J_ACCOLADE_DROITE: return "le symbole « } »";
    case J_DEUX_POINTS: return "le symbole « : »";
    case J_VIRGULE: return "le symbole « , »";
    }
    return "un jeton";
}
