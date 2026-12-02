/* ============================================================
 * lexeur.h —— 词法分析
 * ============================================================ */

#ifndef LUCIOLE_LEXEUR_H
#define LUCIOLE_LEXEUR_H

#include "luciole.h"

typedef enum {
    J_FIN_FICHIER,
    J_NOUVELLE_LIGNE,

    J_ENTIER,
    J_DECIMAL,
    J_CHAINE,
    J_IDENTIFIANT,

    J_SOIT,
    J_VARIABLE,
    J_SI,
    J_ALORS,
    J_SINON,
    J_FIN,
    J_TANT,
    J_QUE,
    J_POUR,
    J_CHAQUE,
    J_DANS,
    J_FAIRE,
    J_FONCTION,
    J_RETOURNER,
    J_ET,
    J_OU,
    J_NON,
    J_VRAI,
    J_FAUX,
    J_RIEN,

    J_PLUS,
    J_MOINS,
    J_ETOILE,
    J_DIVISION,
    J_AFFECTATION,
    J_EGALITE,
    J_INEGALITE,
    J_INFERIEUR,
    J_INFERIEUR_EGAL,
    J_SUPERIEUR,
    J_SUPERIEUR_EGAL,

    J_PARENTHESE_GAUCHE,
    J_PARENTHESE_DROITE,
    J_CROCHET_GAUCHE,
    J_CROCHET_DROIT,
    J_ACCOLADE_GAUCHE,
    J_ACCOLADE_DROITE,
    J_DEUX_POINTS,
    J_VIRGULE
} TypeJeton;

typedef struct {
    TypeJeton type;
    /* 文本型内容：标识符、字符串值、数字原文 */
    char *texte;
    size_t longueur;
    double nombre;
    bool entier;
    Position position;
} Jeton;

typedef struct {
    Jeton *jetons;
    size_t nombre;
    size_t capacite;
} ListeJetons;

bool lexer_analyser(const char *source, const char *fichier, ListeJetons *sortie);
void lexer_liberer(ListeJetons *liste);
const char *nom_jeton(const Jeton *j);

#endif /* LUCIOLE_LEXEUR_H */
