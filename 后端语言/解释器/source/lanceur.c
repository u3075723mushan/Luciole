/* ============================================================
 * lanceur.c —— 双击 Luciole.app 时启动交互式解释器
 *
 * 纯 C99（macOS）：定位包内 Resources/luciole，然后请系统 Terminal
 * 在新窗口中执行它。不依赖任何 .sh/.py/.command 外部脚本。
 * ============================================================ */

#include <limits.h>
#include <libgen.h>
#include <mach-o/dyld.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

/* Échappe un texte pour l’insérer dans une chaîne AppleScript. */
static void echapper_applescript(const char *source, char *sortie,
                                 size_t taille)
{
    size_t j = 0;

    for (size_t i = 0; source[i] != '\0' && j + 2 < taille; i++) {
        if (source[i] == '\\' || source[i] == '"') {
            sortie[j++] = '\\';
        }
        sortie[j++] = source[i];
    }
    sortie[j] = '\0';
}

static int executer_osascript(const char *script)
{
    pid_t pid = fork();
    int statut = 0;

    if (pid == 0) {
        execl("/usr/bin/osascript", "osascript", "-e", script, (char *)NULL);
        _exit(127);
    }
    if (pid < 0) {
        return -1;
    }
    if (waitpid(pid, &statut, 0) < 0) {
        return -1;
    }
    return WIFEXITED(statut) ? WEXITSTATUS(statut) : -1;
}

static void afficher_erreur(const char *message)
{
    char script[2048];

    fprintf(stderr, "Luciole : %s\n", message);
    snprintf(script, sizeof script,
             "display dialog \"%s\" buttons {\"OK\"} "
             "default button 1 with title \"Luciole\"",
             message);
    if (executer_osascript(script) != 0) {
        fprintf(stderr, "Luciole : impossible d’afficher la boîte de dialogue.\n");
    }
}

int main(void)
{
    char executable[PATH_MAX];
    char chemin[PATH_MAX];
    char ressources[PATH_MAX];
    char binaire[PATH_MAX];
    char binaire_as[PATH_MAX * 2];
    char script[PATH_MAX * 5];
    uint32_t taille = sizeof executable;

    if (_NSGetExecutablePath(executable, &taille) != 0) {
        afficher_erreur("chemin du lanceur illisible");
        return 1;
    }
    if (realpath(executable, chemin) == NULL) {
        afficher_erreur("chemin du lanceur introuvable");
        return 1;
    }

    /* …/Luciole.app/Contents/MacOS/Luciole */
    {
        char *dossier = dirname(chemin);
        dossier = dirname(dossier);
        snprintf(ressources, sizeof ressources, "%s/Resources", dossier);
    }
    snprintf(binaire, sizeof binaire, "%s/luciole", ressources);

    if (access(binaire, X_OK) != 0) {
        afficher_erreur("binaire absent de Contents/Resources");
        return 1;
    }

    echapper_applescript(binaire, binaire_as, sizeof binaire_as);

    snprintf(script, sizeof script,
             "tell application \"Terminal\"\n"
             "  activate\n"
             "  do script \"exec \\\"%s\\\"\"\n"
             "end tell",
             binaire_as);

    if (getenv("LUCIOLE_LAUNCHER_ESSAI") != NULL) {
        puts(script);
        return 0;
    }

    if (executer_osascript(script) != 0) {
        afficher_erreur(
            "Impossible d’ouvrir le Terminal. Autorisez Luciole à contrôler "
            "le Terminal dans Réglages Système › Confidentialité et sécurité "
            "› Automatisation, puis réessayez.");
        return 1;
    }
    return 0;
}
