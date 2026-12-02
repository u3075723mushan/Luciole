/* ============================================================
 * grand.c —— 任意精度整数
 *
 * 表示：十进制字符串，可带前导 '-'，不含前导零（"0" 除外）。
 * 只实现整数所需的运算：加、减、乘、比较、取负。
 * 除法则把整数提升为小数（double）处理。
 * ============================================================ */

#include "grand.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* 去掉前导零与多余符号 */
static char *normaliser(char *s)
{
    bool negatif = false;
    char *debut;

    if (s == NULL) {
        return NULL;
    }
    if (*s == '-') {
        negatif = true;
        s++;
    } else if (*s == '+') {
        s++;
    }
    debut = s;
    while (*debut == '0' && debut[1] != '\0') {
        debut++;
    }

    {
        char *resultat = malloc(strlen(debut) + 2);
        char *p = resultat;

        if (resultat == NULL) {
            free(s - (negatif ? 1 : 0));
            return NULL;
        }
        if (negatif && strcmp(debut, "0") != 0) {
            *p++ = '-';
        }
        strcpy(p, debut);
        free(s - (negatif ? 1 : 0) - (s[-1] == '+' ? 1 : 0));
        return resultat;
    }
}

char *grand_depuis_entier(long long v)
{
    char tampon[32];

    snprintf(tampon, sizeof tampon, "%lld", v);
    return strdup(tampon);
}

char *grand_copier(const char *s)
{
    return s ? strdup(s) : NULL;
}

bool grand_est_nul(const char *s)
{
    return s != NULL && (strcmp(s, "0") == 0 || strcmp(s, "-0") == 0);
}

bool grand_est_negatif(const char *s)
{
    return s != NULL && s[0] == '-';
}

static const char *valeur_absolue(const char *s)
{
    return (s != NULL && s[0] == '-') ? s + 1 : s;
}

/* 比较两个非负十进制串 */
static int comparer_abs(const char *a, const char *b)
{
    size_t la = strlen(a);
    size_t lb = strlen(b);

    if (la != lb) {
        return la < lb ? -1 : 1;
    }
    return strcmp(a, b) < 0 ? -1 : (strcmp(a, b) > 0 ? 1 : 0);
}

int grand_comparer(const char *a, const char *b)
{
    bool na;
    bool nb;

    if (a == NULL || b == NULL) {
        return 0;
    }
    na = grand_est_negatif(a) && !grand_est_nul(a);
    nb = grand_est_negatif(b) && !grand_est_nul(b);
    if (na != nb) {
        return na ? -1 : 1;
    }
    if (!na) {
        return comparer_abs(a, b);
    }
    return -comparer_abs(valeur_absolue(a), valeur_absolue(b));
}

/* 非负加法 */
static char *addition_abs(const char *a, const char *b)
{
    size_t la = strlen(a);
    size_t lb = strlen(b);
    size_t lmax = (la > lb ? la : lb) + 1;
    char *r = calloc(lmax + 1, 1);
    int retenue = 0;
    size_t i;

    if (r == NULL) {
        return NULL;
    }
    for (i = 0; i < lmax; i++) {
        int da = (i < la) ? a[la - 1 - i] - '0' : 0;
        int db = (i < lb) ? b[lb - 1 - i] - '0' : 0;
        int somme = da + db + retenue;
        r[lmax - 1 - i] = (char)('0' + somme % 10);
        retenue = somme / 10;
    }
    r[lmax] = '\0';
    return normaliser(r);
}

/* 非负减法 a-b，要求 a >= b */
static char *soustraction_abs(const char *a, const char *b)
{
    size_t la = strlen(a);
    size_t lb = strlen(b);
    char *r = calloc(la + 1, 1);
    int emprunt = 0;
    size_t i;

    if (r == NULL) {
        return NULL;
    }
    for (i = 0; i < la; i++) {
        int da = a[la - 1 - i] - '0' - emprunt;
        int db = (i < lb) ? b[lb - 1 - i] - '0' : 0;
        if (da < db) {
            da += 10;
            emprunt = 1;
        } else {
            emprunt = 0;
        }
        r[la - 1 - i] = (char)('0' + (da - db));
    }
    r[la] = '\0';
    return normaliser(r);
}

char *grand_addition(const char *a, const char *b)
{
    bool na;
    bool nb;

    if (a == NULL || b == NULL) {
        return NULL;
    }
    na = grand_est_negatif(a) && !grand_est_nul(a);
    nb = grand_est_negatif(b) && !grand_est_nul(b);

    if (na == nb) {
        char *somme = addition_abs(valeur_absolue(a), valeur_absolue(b));
        if (somme == NULL) {
            return NULL;
        }
        if (na && !grand_est_nul(somme)) {
            size_t l = strlen(somme);
            char *r = malloc(l + 2);
            if (r == NULL) {
                free(somme);
                return NULL;
            }
            r[0] = '-';
            memcpy(r + 1, somme, l + 1);
            free(somme);
            return r;
        }
        return somme;
    }

    /* 异号：大减小，符号跟随绝对值较大者 */
    {
        int cmp = comparer_abs(valeur_absolue(a), valeur_absolue(b));
        char *diff;

        if (cmp == 0) {
            return strdup("0");
        }
        if (cmp > 0) {
            diff = soustraction_abs(valeur_absolue(a), valeur_absolue(b));
            if (diff != NULL && na && !grand_est_nul(diff)) {
                size_t l = strlen(diff);
                char *r = malloc(l + 2);
                if (r == NULL) {
                    free(diff);
                    return NULL;
                }
                r[0] = '-';
                memcpy(r + 1, diff, l + 1);
                free(diff);
                return r;
            }
            return diff;
        }
        diff = soustraction_abs(valeur_absolue(b), valeur_absolue(a));
        if (diff != NULL && nb && !grand_est_nul(diff)) {
            size_t l = strlen(diff);
            char *r = malloc(l + 2);
            if (r == NULL) {
                free(diff);
                return NULL;
            }
            r[0] = '-';
            memcpy(r + 1, diff, l + 1);
            free(diff);
            return r;
        }
        return diff;
    }
}

char *grand_negation(const char *a)
{
    size_t l;

    if (a == NULL || grand_est_nul(a)) {
        return strdup("0");
    }
    l = strlen(a);
    if (a[0] == '-') {
        return strdup(a + 1);
    }
    {
        char *r = malloc(l + 2);
        if (r == NULL) {
            return NULL;
        }
        r[0] = '-';
        memcpy(r + 1, a, l + 1);
        return r;
    }
}

char *grand_soustraction(const char *a, const char *b)
{
    char *negatif_b = grand_negation(b);
    char *r;

    if (negatif_b == NULL) {
        return NULL;
    }
    r = grand_addition(a, negatif_b);
    free(negatif_b);
    return r;
}

char *grand_multiplication(const char *a, const char *b)
{
    const char *aa;
    const char *bb;
    size_t la;
    size_t lb;
    int *chiffres;
    size_t i;
    size_t j;
    char *r;
    size_t debut;
    bool negatif;

    if (a == NULL || b == NULL) {
        return NULL;
    }
    if (grand_est_nul(a) || grand_est_nul(b)) {
        return strdup("0");
    }

    negatif = (grand_est_negatif(a) != grand_est_negatif(b));
    aa = valeur_absolue(a);
    bb = valeur_absolue(b);
    la = strlen(aa);
    lb = strlen(bb);

    chiffres = calloc(la + lb, sizeof(int));
    if (chiffres == NULL) {
        return NULL;
    }
    /* chiffres[k] 保存从低位起的第 k 位，索引 0 是最低位 */
    for (i = 0; i < la; i++) {
        for (j = 0; j < lb; j++) {
            chiffres[i + j] += (aa[la - 1 - i] - '0') * (bb[lb - 1 - j] - '0');
        }
    }
    for (i = 0; i + 1 < la + lb; i++) {
        chiffres[i + 1] += chiffres[i] / 10;
        chiffres[i] %= 10;
    }

    r = malloc(la + lb + 2);
    if (r == NULL) {
        free(chiffres);
        return NULL;
    }
    {
        size_t pos = 0;
        long dernier = (long)(la + lb) - 1;

        /* 跳过最高位的零 */
        while (dernier > 0 && chiffres[dernier] == 0) {
            dernier--;
        }
        if (negatif) {
            r[pos++] = '-';
        }
        for (long k = dernier; k >= 0; k--) {
            r[pos++] = (char)('0' + chiffres[k]);
        }
        r[pos] = '\0';
    }
    free(chiffres);
    (void)debut;
    return r;
}

/* 大的十进制串转 double（用于除法或转小数） */
double grand_vers_double(const char *s)
{
    if (s == NULL) {
        return 0.0;
    }
    return strtod(s, NULL);
}

bool grand_tient_dans_double(const char *s)
{
    /* Seuil conservateur : au-delà de 2^53, un double ne représente plus
     * tous les entiers. On conserve alors la forme décimale exacte, sinon
     * une opération ultérieure perdrait des chiffres silencieusement. */
    return s != NULL && strlen(valeur_absolue(s)) <= 15;
}
