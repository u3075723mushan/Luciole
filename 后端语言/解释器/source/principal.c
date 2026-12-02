/* ============================================================
 * principal.c —— 命令行入口与交互式终端
 *
 * 用法：
 *   luciole                       进入交互式终端 (REPL)
 *   luciole exécuter fichier.luc  执行脚本
 *   luciole --aide                显示帮助
 *
 * 双击（无参数）即进入交互模式。
 * ============================================================ */

#include "analyseur.h"
#include "interpreteur.h"
#include "lexeur.h"
#include "luciole.h"

#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define VERSION "0.2.0"

static char *lire_fichier(const char *chemin, size_t *taille)
{
    FILE *f = fopen(chemin, "rb");
    char *contenu;
    long t;

    if (f == NULL) {
        return NULL;
    }
    fseek(f, 0, SEEK_END);
    t = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (t < 0) {
        fclose(f);
        return NULL;
    }
    contenu = malloc((size_t)t + 1);
    if (contenu == NULL) {
        fclose(f);
        return NULL;
    }
    if (fread(contenu, 1, (size_t)t, f) != (size_t)t) {
        free(contenu);
        fclose(f);
        return NULL;
    }
    contenu[t] = '\0';
    fclose(f);
    if (taille != NULL) {
        *taille = (size_t)t;
    }
    return contenu;
}

static int executer_source_session(const char *source, const char *fichier)
{
    ListeJetons jetons;
    Programme programme;
    int resultat;

    erreur_reinitialiser();
    if (!lexer_analyser(source, fichier, &jetons)) {
        erreur_afficher(stderr, source);
        lexer_liberer(&jetons);
        return 1;
    }
    if (!analyser_programme(&jetons, &programme)) {
        erreur_afficher(stderr, source);
        lexer_liberer(&jetons);
        return 1;
    }
    resultat = interpreter_session_executer(&programme);
    if (resultat != 0) {
        /* Vider la sortie standard avant l’erreur : les deux flux vont
         * souvent vers le même tuyau, et l’ordre doit rester celui de
         * l’exécution. */
        fflush(stdout);
        erreur_afficher(stderr, source);
    }
    programme_liberer(&programme);
    lexer_liberer(&jetons);
    return resultat;
}

static int executer_source(const char *source, const char *fichier)
{
    ListeJetons jetons;
    Programme programme;
    int resultat;

    erreur_reinitialiser();

    if (!lexer_analyser(source, fichier, &jetons)) {
        erreur_afficher(stderr, source);
        lexer_liberer(&jetons);
        return 1;
    }
    if (!analyser_programme(&jetons, &programme)) {
        erreur_afficher(stderr, source);
        lexer_liberer(&jetons);
        return 1;
    }

    resultat = interpreter_programme(&programme, source, fichier);
    if (resultat != 0) {
        fflush(stdout);
        erreur_afficher(stderr, source);
    }

    programme_liberer(&programme);
    lexer_liberer(&jetons);
    return resultat;
}

static int executer_fichier(const char *chemin)
{
    size_t taille = 0;
    char *source = lire_fichier(chemin, &taille);
    int resultat;

    (void)taille;
    if (source == NULL) {
        fprintf(stderr, "Erreur de fichier : le fichier « %s » est introuvable.\n",
                chemin);
        return 3;
    }
    resultat = executer_source(source, chemin);
    free(source);
    return resultat;
}

/* ------------------------------------------------------------------
 * Terminal interactif
 *
 * 多行输入：以「..」提示继续，输入空行或「fin」结构完整时执行。
 * 简化做法：累积行直到出现语法错误「意外结束」，否则执行。
 * ------------------------------------------------------------------ */
static bool source_incomplete(const char *source)
{
    ListeJetons jetons;
    Programme programme;
    bool incomplete = false;

    erreur_reinitialiser();
    if (!lexer_analyser(source, "<interactif>", &jetons)) {
        /* Une erreur lexicale n’est jamais une simple continuation. */
        lexer_liberer(&jetons);
        return false;
    }
    if (!analyser_programme(&jetons, &programme)) {
        const char *message = erreur_message_courant();

        /* Seules les erreurs « il manque la fin d’un bloc » ou « fin du
         * fichier atteinte » invitent à saisir la suite ; une vraie faute
         * de syntaxe est signalée immédiatement. */
        incomplete = erreur_type_courante() == ERREUR_SYNTAXE &&
                     (strstr(message, "fin du fichier") != NULL ||
                      strstr(message, "n’est pas terminé") != NULL ||
                      strstr(message, "n'est pas terminé") != NULL);
    } else {
        programme_liberer(&programme);
    }
    lexer_liberer(&jetons);
    erreur_reinitialiser();
    return incomplete;
}

static int terminal_interactif(void)
{
    char ligne[4096];
    char *tampon = NULL;
    size_t longueur = 0;
    bool est_terminal = isatty(fileno(stdin)) != 0;

    printf("Luciole %s — terminal interactif\n", VERSION);
    printf("Tapez « quitter » pour sortir.\n\n");
    interpreter_session_ouvrir();

    for (;;) {
        bool continuer;

        if (est_terminal) {
            fputs(longueur == 0 ? "luciole> " : "      ..> ", stdout);
            fflush(stdout);
        }

        if (fgets(ligne, sizeof ligne, stdin) == NULL) {
            break;
        }

        {
            size_t l = strlen(ligne);
            while (l > 0 && (ligne[l - 1] == '\n' || ligne[l - 1] == '\r')) {
                ligne[--l] = '\0';
            }
        }

        if (longueur == 0 && strcmp(ligne, "quitter") == 0) {
            break;
        }
        if (longueur == 0 && ligne[0] == '\0') {
            continue;
        }

        {
            size_t l = strlen(ligne);
            tampon = realloc(tampon, longueur + l + 2);
            if (tampon == NULL) {
                break;
            }
            memcpy(tampon + longueur, ligne, l);
            longueur += l;
            tampon[longueur++] = '\n';
            tampon[longueur] = '\0';
        }

        continuer = source_incomplete(tampon);
        if (continuer) {
            continue;
        }

        executer_source_session(tampon, "<interactif>");
        free(tampon);
        tampon = NULL;
        longueur = 0;
    }

    free(tampon);
    interpreter_session_fermer();
    return 0;
}

static void afficher_aide(void)
{
    printf(
        "Luciole — un langage de programmation en français.\n"
        "\n"
        "UTILISATION\n"
        "    luciole                       entre dans le terminal interactif\n"
        "    luciole exécuter FICHIER.luc  analyse et exécute un programme\n"
        "    luciole --aide                affiche cette aide\n"
        "    luciole --version             affiche la version\n"
        "\n"
        "CODES DE SORTIE\n"
        "    0  succès\n"
        "    1  erreur lexicale, syntaxique ou d’exécution\n"
        "    2  usage invalide\n"
        "    3  fichier introuvable\n"
        "\n"
        "EXEMPLES\n"
        "    luciole exécuter ../示例/bonjour.luc\n");
}

int main(int argc, char **argv)
{
    if (argc == 1) {
        return terminal_interactif();
    }

    if (strcmp(argv[1], "--aide") == 0 || strcmp(argv[1], "-h") == 0 ||
        strcmp(argv[1], "--help") == 0) {
        afficher_aide();
        return 0;
    }
    if (strcmp(argv[1], "--version") == 0) {
        printf("Luciole %s (interpréteur C)\n", VERSION);
        return 0;
    }
    if (strcmp(argv[1], "exécuter") == 0) {
        if (argc < 3) {
            fprintf(stderr, "Erreur d’usage : « exécuter » attend un fichier.\n");
            return 2;
        }
        return executer_fichier(argv[2]);
    }

    /* 允许直接传文件名 */
    if (strstr(argv[1], ".luc") != NULL) {
        return executer_fichier(argv[1]);
    }

    fprintf(stderr, "Erreur d’usage : commande « %s » inconnue.\n", argv[1]);
    return 2;
}
