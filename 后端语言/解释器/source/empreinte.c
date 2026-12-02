/* ============================================================
 * empreinte.c —— SHA-256, HMAC, PBKDF2, base64 et aléa
 *
 * Implémentation C99 pure (FIPS 180-4, RFC 2104, RFC 2898). Aucun
 * appel à OpenSSL : le binaire reste autonome et sans dépendance.
 * ============================================================ */

#include "empreinte.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* ------------------------------------------------------------------
 * SHA-256
 * ------------------------------------------------------------------ */
typedef struct {
    uint32_t etat[8];
    uint64_t total;      /* octets déjà absorbés */
    unsigned char bloc[64];
    size_t rempli;
} Sha256;

static const uint32_t K[64] = {
    0x428a2f98u, 0x71374491u, 0xb5c0fbcfu, 0xe9b5dba5u,
    0x3956c25bu, 0x59f111f1u, 0x923f82a4u, 0xab1c5ed5u,
    0xd807aa98u, 0x12835b01u, 0x243185beu, 0x550c7dc3u,
    0x72be5d74u, 0x80deb1feu, 0x9bdc06a7u, 0xc19bf174u,
    0xe49b69c1u, 0xefbe4786u, 0x0fc19dc6u, 0x240ca1ccu,
    0x2de92c6fu, 0x4a7484aau, 0x5cb0a9dcu, 0x76f988dau,
    0x983e5152u, 0xa831c66du, 0xb00327c8u, 0xbf597fc7u,
    0xc6e00bf3u, 0xd5a79147u, 0x06ca6351u, 0x14292967u,
    0x27b70a85u, 0x2e1b2138u, 0x4d2c6dfcu, 0x53380d13u,
    0x650a7354u, 0x766a0abbu, 0x81c2c92eu, 0x92722c85u,
    0xa2bfe8a1u, 0xa81a664bu, 0xc24b8b70u, 0xc76c51a3u,
    0xd192e819u, 0xd6990624u, 0xf40e3585u, 0x106aa070u,
    0x19a4c116u, 0x1e376c08u, 0x2748774cu, 0x34b0bcb5u,
    0x391c0cb3u, 0x4ed8aa4au, 0x5b9cca4fu, 0x682e6ff3u,
    0x748f82eeu, 0x78a5636fu, 0x84c87814u, 0x8cc70208u,
    0x90befffau, 0xa4506cebu, 0xbef9a3f7u, 0xc67178f2u
};

static uint32_t tourner_droite(uint32_t x, unsigned n)
{
    return (x >> n) | (x << (32 - n));
}

static void sha256_initialiser(Sha256 *c)
{
    c->etat[0] = 0x6a09e667u;
    c->etat[1] = 0xbb67ae85u;
    c->etat[2] = 0x3c6ef372u;
    c->etat[3] = 0xa54ff53au;
    c->etat[4] = 0x510e527fu;
    c->etat[5] = 0x9b05688cu;
    c->etat[6] = 0x1f83d9abu;
    c->etat[7] = 0x5be0cd19u;
    c->total = 0;
    c->rempli = 0;
}

static void sha256_bloc(Sha256 *c, const unsigned char *bloc)
{
    uint32_t w[64];

    for (unsigned i = 0; i < 16; i++) {
        w[i] = ((uint32_t)bloc[i * 4] << 24) |
               ((uint32_t)bloc[i * 4 + 1] << 16) |
               ((uint32_t)bloc[i * 4 + 2] << 8) |
               (uint32_t)bloc[i * 4 + 3];
    }
    for (unsigned i = 16; i < 64; i++) {
        uint32_t s0 = tourner_droite(w[i - 15], 7) ^
                      tourner_droite(w[i - 15], 18) ^ (w[i - 15] >> 3);
        uint32_t s1 = tourner_droite(w[i - 2], 17) ^
                      tourner_droite(w[i - 2], 19) ^ (w[i - 2] >> 10);
        w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }

    {
        uint32_t a = c->etat[0];
        uint32_t b = c->etat[1];
        uint32_t cc = c->etat[2];
        uint32_t d = c->etat[3];
        uint32_t e = c->etat[4];
        uint32_t f = c->etat[5];
        uint32_t g = c->etat[6];
        uint32_t h = c->etat[7];

        for (unsigned i = 0; i < 64; i++) {
            uint32_t S1 = tourner_droite(e, 6) ^ tourner_droite(e, 11) ^
                          tourner_droite(e, 25);
            uint32_t ch = (e & f) ^ ((~e) & g);
            uint32_t t1 = h + S1 + ch + K[i] + w[i];
            uint32_t S0 = tourner_droite(a, 2) ^ tourner_droite(a, 13) ^
                          tourner_droite(a, 22);
            uint32_t maj = (a & b) ^ (a & cc) ^ (b & cc);
            uint32_t t2 = S0 + maj;

            h = g;
            g = f;
            f = e;
            e = d + t1;
            d = cc;
            cc = b;
            b = a;
            a = t1 + t2;
        }

        c->etat[0] += a;
        c->etat[1] += b;
        c->etat[2] += cc;
        c->etat[3] += d;
        c->etat[4] += e;
        c->etat[5] += f;
        c->etat[6] += g;
        c->etat[7] += h;
    }
}

static void sha256_absorber(Sha256 *c, const unsigned char *donnees,
                            size_t longueur)
{
    c->total += (uint64_t)longueur;
    while (longueur > 0) {
        size_t place = sizeof c->bloc - c->rempli;
        size_t n = longueur < place ? longueur : place;

        memcpy(c->bloc + c->rempli, donnees, n);
        c->rempli += n;
        donnees += n;
        longueur -= n;
        if (c->rempli == sizeof c->bloc) {
            sha256_bloc(c, c->bloc);
            c->rempli = 0;
        }
    }
}

static void sha256_finaliser(Sha256 *c, unsigned char sortie[EMPREINTE_TAILLE])
{
    uint64_t bits = c->total * 8;
    unsigned char bourrage[64];
    unsigned char longueur_octets[8];
    size_t rempli = c->rempli;
    size_t longueur;

    memset(bourrage, 0, sizeof bourrage);
    bourrage[0] = 0x80;
    /* 1 octet 0x80, puis des zéros, puis la longueur en bits sur 8 octets. */
    longueur = (rempli < 56) ? (56 - rempli) : (120 - rempli);
    sha256_absorber(c, bourrage, longueur);
    for (unsigned i = 0; i < 8; i++) {
        longueur_octets[i] = (unsigned char)((bits >> (56 - 8 * i)) & 0xFF);
    }
    sha256_absorber(c, longueur_octets, 8);

    for (unsigned i = 0; i < 8; i++) {
        sortie[i * 4] = (unsigned char)(c->etat[i] >> 24);
        sortie[i * 4 + 1] = (unsigned char)(c->etat[i] >> 16);
        sortie[i * 4 + 2] = (unsigned char)(c->etat[i] >> 8);
        sortie[i * 4 + 3] = (unsigned char)c->etat[i];
    }
}

void empreinte_sha256(const void *donnees, size_t longueur,
                      unsigned char sortie[EMPREINTE_TAILLE])
{
    Sha256 c;

    sha256_initialiser(&c);
    sha256_absorber(&c, (const unsigned char *)donnees, longueur);
    sha256_finaliser(&c, sortie);
}

/* ------------------------------------------------------------------
 * HMAC-SHA256
 * ------------------------------------------------------------------ */
void empreinte_hmac_sha256(const void *cle, size_t longueur_cle,
                           const void *message, size_t longueur_message,
                           unsigned char sortie[EMPREINTE_TAILLE])
{
    unsigned char bloc_cle[64];
    unsigned char interieur[EMPREINTE_TAILLE];
    Sha256 c;

    memset(bloc_cle, 0, sizeof bloc_cle);
    if (longueur_cle > sizeof bloc_cle) {
        empreinte_sha256(cle, longueur_cle, bloc_cle);
    } else if (longueur_cle > 0) {
        memcpy(bloc_cle, cle, longueur_cle);
    }

    for (size_t i = 0; i < sizeof bloc_cle; i++) {
        bloc_cle[i] ^= 0x36;
    }
    sha256_initialiser(&c);
    sha256_absorber(&c, bloc_cle, sizeof bloc_cle);
    sha256_absorber(&c, (const unsigned char *)message, longueur_message);
    sha256_finaliser(&c, interieur);

    for (size_t i = 0; i < sizeof bloc_cle; i++) {
        bloc_cle[i] ^= 0x36 ^ 0x5c;
    }
    sha256_initialiser(&c);
    sha256_absorber(&c, bloc_cle, sizeof bloc_cle);
    sha256_absorber(&c, interieur, sizeof interieur);
    sha256_finaliser(&c, sortie);
}

/* ------------------------------------------------------------------
 * PBKDF2-HMAC-SHA256
 * ------------------------------------------------------------------ */
void empreinte_pbkdf2_sha256(const void *mot_de_passe, size_t longueur_mot,
                             const void *sel, size_t longueur_sel,
                             unsigned int iterations,
                             unsigned char sortie[EMPREINTE_TAILLE])
{
    unsigned char bloc[4];
    unsigned char u[EMPREINTE_TAILLE];
    unsigned char t[EMPREINTE_TAILLE];

    if (iterations == 0) {
        iterations = 1;
    }

    /* Longueur dérivée = 32 octets = un seul bloc (hLen = 32). */
    bloc[0] = 0;
    bloc[1] = 0;
    bloc[2] = 0;
    bloc[3] = 1;

    {
        unsigned char *sel_prolonge = malloc(longueur_sel + 4);
        if (sel_prolonge == NULL) {
            memset(sortie, 0, EMPREINTE_TAILLE);
            return;
        }
        if (longueur_sel > 0) {
            memcpy(sel_prolonge, sel, longueur_sel);
        }
        memcpy(sel_prolonge + longueur_sel, bloc, 4);
        empreinte_hmac_sha256(mot_de_passe, longueur_mot, sel_prolonge,
                              longueur_sel + 4, u);
        free(sel_prolonge);
    }
    memcpy(t, u, EMPREINTE_TAILLE);

    for (unsigned int i = 1; i < iterations; i++) {
        empreinte_hmac_sha256(mot_de_passe, longueur_mot, u,
                              EMPREINTE_TAILLE, u);
        for (size_t k = 0; k < EMPREINTE_TAILLE; k++) {
            t[k] ^= u[k];
        }
    }
    memcpy(sortie, t, EMPREINTE_TAILLE);
}

/* ------------------------------------------------------------------
 * Encodages
 * ------------------------------------------------------------------ */
char *empreinte_vers_hex(const unsigned char *octets, size_t nombre)
{
    static const char chiffres[] = "0123456789abcdef";
    char *sortie = malloc(nombre * 2 + 1);

    if (sortie == NULL) {
        return NULL;
    }
    for (size_t i = 0; i < nombre; i++) {
        sortie[i * 2] = chiffres[octets[i] >> 4];
        sortie[i * 2 + 1] = chiffres[octets[i] & 0x0F];
    }
    sortie[nombre * 2] = '\0';
    return sortie;
}

char *empreinte_base64(const unsigned char *donnees, size_t longueur)
{
    static const char TABLE[] =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    size_t sortie_l = ((longueur + 2) / 3) * 4;
    char *sortie = malloc(sortie_l + 1);
    size_t i;
    size_t j = 0;

    if (sortie == NULL) {
        return NULL;
    }
    for (i = 0; i + 2 < longueur; i += 3) {
        uint32_t triple = ((uint32_t)donnees[i] << 16) |
                          ((uint32_t)donnees[i + 1] << 8) | donnees[i + 2];
        sortie[j++] = TABLE[(triple >> 18) & 0x3F];
        sortie[j++] = TABLE[(triple >> 12) & 0x3F];
        sortie[j++] = TABLE[(triple >> 6) & 0x3F];
        sortie[j++] = TABLE[triple & 0x3F];
    }
    if (i < longueur) {
        uint32_t triple = (uint32_t)donnees[i] << 16;
        bool deux = (i + 1 < longueur);

        if (deux) {
            triple |= (uint32_t)donnees[i + 1] << 8;
        }
        sortie[j++] = TABLE[(triple >> 18) & 0x3F];
        sortie[j++] = TABLE[(triple >> 12) & 0x3F];
        sortie[j++] = deux ? TABLE[(triple >> 6) & 0x3F] : '=';
        sortie[j++] = '=';
    }
    sortie[j] = '\0';
    return sortie;
}

/* ------------------------------------------------------------------
 * Aléa
 * ------------------------------------------------------------------ */
void empreinte_aleatoire(unsigned char *sortie, size_t nombre)
{
    bool rempli = false;

#ifndef _WIN32
    /* /dev/urandom fournit un aléa de qualité cryptographique. */
    {
        FILE *flux = fopen("/dev/urandom", "rb");

        if (flux != NULL) {
            rempli = fread(sortie, 1, nombre, flux) == nombre;
            fclose(flux);
        }
    }
#endif

    if (!rempli) {
        /* Repli déterministe mais imprévisible : horloge + rand(). */
        static bool initialise = false;
        unsigned long long graine;

        if (!initialise) {
            srand((unsigned)time(NULL) ^ (unsigned)clock());
            initialise = true;
        }
        graine = (unsigned long long)time(NULL) * 1000003ull +
                 (unsigned long long)clock();
        for (size_t i = 0; i < nombre; i++) {
            graine = graine * 6364136223846793005ull + 1442695040888963407ull;
            sortie[i] = (unsigned char)((graine >> 33) ^ (unsigned)rand());
        }
    }
}
