/* ============================================================
 * luciole.h —— 解释器公共定义
 *
 * 纯 C99 实现：不依赖外部脚本，不调用其他解释器。
 * 所有名字、注释、用户可见的错误信息均使用法语。
 * ============================================================ */

#ifndef LUCIOLE_H
#define LUCIOLE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

/* ------------------------------------------------------------------
 * 位置与错误
 * ------------------------------------------------------------------ */
typedef struct {
    const char *fichier;
    int ligne;
    int colonne;
} Position;

typedef enum {
    ERREUR_LEXICALE,
    ERREUR_SYNTAXE,
    ERREUR_NOM,
    ERREUR_LIAISON,
    ERREUR_TYPE,
    ERREUR_VALEUR,
    ERREUR_EXECUTION,
    ERREUR_MEMOIRE
} TypeErreur;

const char *libelle_erreur(TypeErreur type);

/* 全局错误状态：一次只有一个错误处于活动状态。 */
void erreur_signaler(TypeErreur type, Position pos, const char *format, ...);
bool erreur_presente(void);
void erreur_afficher(FILE *flux, const char *source);
void erreur_reinitialiser(void);
TypeErreur erreur_type_courante(void);
const char *erreur_message_courant(void);
Position erreur_position_courante(void);

/* ------------------------------------------------------------------
 * Valeurs
 * ------------------------------------------------------------------ */
typedef enum {
    V_RIEN,
    V_NOMBRE,
    V_TEXTE,
    V_BOOLEEN,
    V_LISTE,
    V_DICTIONNAIRE,
    V_FONCTION,
    V_NATIVE
} TypeValeur;

typedef struct Valeur Valeur;
typedef struct Objet Objet;

/* 函数值（用户定义） */
typedef struct Fonction Fonction;

/* 引用计数：值的复制/释放会调整引用；函数捕获的端口同样被保持。 */
void fonction_retenir(Fonction *f);
void fonction_relacher(Fonction *f);

/* 原生函数签名 */
typedef Valeur (*NativeFn)(Valeur *arguments, int nombre, Position pos);

typedef struct {
    const char *nom;
    NativeFn appel;
    int arite;          /* -1 = 可变 */
    int arite_min;
    int arite_max;
} Native;

struct Valeur {
    TypeValeur type;
    /* Grand entier : représentation décimale exacte. Non NULL uniquement
     * pour un entier hors du domaine exact de double (|v| > 2^53). */
    char *grand;
    union {
        double nombre;      /* 小数，或安全范围内的整数 */
        struct {
            char *donnees;
            size_t longueur;
            bool entier;    /* 仅对 V_NOMBRE 有意义 */
        } texte;
        bool booleen;
        Objet *objet;       /* 列表 / 字典 */
        Fonction *fonction;
        const Native *native;
    } comme;
};

/* 值构造与释放 */
Valeur valeur_rien(void);
Valeur valeur_nombre(double n, bool entier);
Valeur valeur_grand(const char *decimal);  /* 不接管指针 */
Valeur valeur_texte(const char *s, size_t longueur);
Valeur valeur_texte_copie(const char *s);
Valeur valeur_booleen(bool b);
Valeur valeur_liste(void);
Valeur valeur_dictionnaire(void);
Valeur valeur_copier(Valeur v);
void valeur_liberer(Valeur *v);

const char *nom_type_valeur(const Valeur *v);
void valeur_afficher(FILE *flux, const Valeur *v);
char *valeur_vers_texte(const Valeur *v);  /* 调用者负责 free */
bool valeur_egale(const Valeur *a, const Valeur *b);

/* 对象：列表与字典 */
Objet *objet_liste_creer(void);
Objet *objet_dictionnaire_creer(void);
void objet_retenir(Objet *o);
void objet_relacher(Objet *o);

size_t liste_taille(Objet *liste);
Valeur liste_obtenir(Objet *liste, size_t index);
void liste_ajouter(Objet *liste, Valeur v);
void liste_definir(Objet *liste, size_t index, Valeur v);
Valeur liste_retirer_dernier(Objet *liste);   /* 缩短并返回末尾元素 */
void liste_echanger(Objet *liste, size_t i, size_t j);

size_t dictionnaire_taille(Objet *dico);
Valeur *dictionnaire_chercher(Objet *dico, const char *cle);
void dictionnaire_definir(Objet *dico, const char *cle, Valeur v);
void dictionnaire_supprimer(Objet *dico, const char *cle);
const char *dictionnaire_cle_a(Objet *dico, size_t index);
Valeur dictionnaire_valeur_a(Objet *dico, size_t index);

/* ------------------------------------------------------------------
 * UTF-8
 * ------------------------------------------------------------------ */
size_t utf8_longueur(const char *s);            /* 字符（码点）数 */
size_t utf8_octets(const char *s, size_t n);    /* 前 n 个字符的字节数 */
size_t utf8_longueur_n(const char *s, size_t octets);  /* 前 octets 字节的字符数 */
uint32_t utf8_decoder(const char *s, size_t *avance);
void utf8_encoder(uint32_t cp, char *sortie, size_t *taille);

#endif /* LUCIOLE_H */
