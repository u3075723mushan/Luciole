#include "websocket.h"

#include "page_util.h"

#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <poll.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

struct WsClient {
    int socket;
    char *hote;
    char *chemin;
    bool ferme;
};

static void base64_encoder(const unsigned char *source, size_t longueur,
                           char *sortie)
{
    static const char TABLE[] =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    size_t i = 0, j = 0;

    while (i < longueur) {
        uint32_t bloc = (uint32_t)source[i] << 16;

        if (i + 1 < longueur) bloc |= (uint32_t)source[i + 1] << 8;
        if (i + 2 < longueur) bloc |= source[i + 2];
        sortie[j++] = TABLE[(bloc >> 18) & 0x3F];
        sortie[j++] = TABLE[(bloc >> 12) & 0x3F];
        sortie[j++] = i + 1 < longueur ? TABLE[(bloc >> 6) & 0x3F] : '=';
        sortie[j++] = i + 2 < longueur ? TABLE[bloc & 0x3F] : '=';
        i += 3;
    }
    sortie[j] = '\0';
}

static bool analyser_url(const char *url, char **hote, char **port, char **chemin)
{
    const char *debut;
    const char *slash;
    const char *deux_points;
    char *autorite;

    if (url == NULL || strncmp(url, "ws://", 5) != 0) {
        return false;
    }
    debut = url + 5;
    slash = strchr(debut, '/');
    if (slash == NULL) {
        autorite = page_dupliquer(debut);
        *chemin = page_dupliquer("/");
    } else {
        autorite = page_dupliquer_n(debut, (size_t)(slash - debut));
        *chemin = page_dupliquer(slash);
    }
    if (autorite == NULL) {
        return false;
    }
    deux_points = strrchr(autorite, ':');
    if (deux_points != NULL) {
        *hote = page_dupliquer_n(autorite, (size_t)(deux_points - autorite));
        *port = page_dupliquer(deux_points + 1);
    } else {
        *hote = page_dupliquer(autorite);
        *port = page_dupliquer("80");
    }
    free(autorite);
    return *hote != NULL && *port != NULL && *chemin != NULL;
}

static bool envoyer_tout(int socket, const void *donnees, size_t longueur)
{
    const unsigned char *p = donnees;
    size_t envoye = 0;

    while (envoye < longueur) {
        ssize_t n = send(socket, p + envoye, longueur - envoye, 0);

        if (n <= 0) {
            return false;
        }
        envoye += (size_t)n;
    }
    return true;
}

WsClient *ws_connecter(const char *url, char **erreur)
{
    WsClient *client;
    char *hote = NULL, *port = NULL, *chemin = NULL;
    struct addrinfo indices;
    struct addrinfo *resultats = NULL;
    int connecte = -1;

    if (erreur != NULL) {
        *erreur = NULL;
    }
    if (strncmp(url != NULL ? url : "", "wss://", 6) == 0) {
        if (erreur != NULL) {
            *erreur = page_dupliquer(
                "wss:// n’est pas encore pris en charge par le client WebSocket natif.");
        }
        return NULL;
    }
    if (!analyser_url(url, &hote, &port, &chemin)) {
        if (erreur != NULL) {
            *erreur = page_dupliquer("URL WebSocket invalide (ws:// attendu).");
        }
        return NULL;
    }
    memset(&indices, 0, sizeof indices);
    indices.ai_family = AF_UNSPEC;
    indices.ai_socktype = SOCK_STREAM;
    if (getaddrinfo(hote, port, &indices, &resultats) != 0) {
        if (erreur != NULL) {
            *erreur = page_dupliquer("Hôte WebSocket introuvable.");
        }
        free(hote); free(port); free(chemin);
        return NULL;
    }
    for (struct addrinfo *r = resultats; r != NULL; r = r->ai_next) {
        connecte = socket(r->ai_family, r->ai_socktype, r->ai_protocol);
        if (connecte < 0) {
            continue;
        }
        if (connect(connecte, r->ai_addr, r->ai_addrlen) == 0) {
            break;
        }
        close(connecte);
        connecte = -1;
    }
    freeaddrinfo(resultats);
    if (connecte < 0) {
        if (erreur != NULL) {
            *erreur = page_dupliquer("Connexion WebSocket refusée.");
        }
        free(hote); free(port); free(chemin);
        return NULL;
    }
    {
        unsigned char aleatoire[16];
        char cle[32];
        char requete[1024];
        char reponse[2048];
        ssize_t lus;
        size_t total = 0;

        for (size_t i = 0; i < sizeof aleatoire; i++) {
            aleatoire[i] = (unsigned char)(arc4random() & 0xFF);
        }
        base64_encoder(aleatoire, sizeof aleatoire, cle);
        snprintf(requete, sizeof requete,
                 "GET %s HTTP/1.1\r\n"
                 "Host: %s:%s\r\n"
                 "Upgrade: websocket\r\n"
                 "Connection: Upgrade\r\n"
                 "Sec-WebSocket-Key: %s\r\n"
                 "Sec-WebSocket-Version: 13\r\n\r\n",
                 chemin, hote, port, cle);
        if (!envoyer_tout(connecte, requete, strlen(requete))) {
            if (erreur != NULL) *erreur = page_dupliquer("Écriture WebSocket impossible.");
            close(connecte);
            free(hote); free(port); free(chemin);
            return NULL;
        }
        while (total < sizeof reponse - 1) {
            lus = recv(connecte, reponse + total, sizeof reponse - 1 - total, 0);
            if (lus <= 0) {
                break;
            }
            total += (size_t)lus;
            reponse[total] = '\0';
            if (strstr(reponse, "\r\n\r\n") != NULL) {
                break;
            }
        }
        reponse[total] = '\0';
        if (strstr(reponse, "101") == NULL ||
            strstr(reponse, "Sec-WebSocket-Accept") == NULL) {
            if (erreur != NULL) {
                *erreur = page_dupliquer("Le serveur n’a pas accepté la connexion WebSocket.");
            }
            close(connecte);
            free(hote); free(port); free(chemin);
            return NULL;
        }
    }
    client = calloc(1, sizeof *client);
    if (client == NULL) {
        close(connecte);
        free(hote); free(port); free(chemin);
        return NULL;
    }
    client->socket = connecte;
    client->hote = hote;
    client->chemin = chemin;
    free(port);
    fcntl(client->socket, F_SETFL, fcntl(client->socket, F_GETFL, 0) | O_NONBLOCK);
    return client;
}

static bool envoyer_trame(WsClient *client, const char *texte, int opcode)
{
    size_t longueur = texte != NULL ? strlen(texte) : 0;
    unsigned char entete[14];
    size_t taille_entete = 0;
    unsigned char masque[4];
    unsigned char *charge;

    if (client == NULL || client->ferme) {
        return false;
    }
    entete[taille_entete++] = (unsigned char)(0x80 | (opcode & 0x0F));
    if (longueur < 126) {
        entete[taille_entete++] = (unsigned char)(0x80 | longueur);
    } else if (longueur < 65536) {
        entete[taille_entete++] = 0x80 | 126;
        entete[taille_entete++] = (unsigned char)((longueur >> 8) & 0xFF);
        entete[taille_entete++] = (unsigned char)(longueur & 0xFF);
    } else {
        entete[taille_entete++] = 0x80 | 127;
        for (int i = 7; i >= 0; i--) {
            entete[taille_entete++] = (unsigned char)((longueur >> (i * 8)) & 0xFF);
        }
    }
    for (size_t i = 0; i < 4; i++) {
        masque[i] = (unsigned char)(arc4random() & 0xFF);
        entete[taille_entete++] = masque[i];
    }
    charge = malloc(longueur > 0 ? longueur : 1);
    if (charge == NULL) {
        return false;
    }
    for (size_t i = 0; i < longueur; i++) {
        charge[i] = (unsigned char)texte[i] ^ masque[i % 4];
    }
    if (!envoyer_tout(client->socket, entete, taille_entete) ||
        !envoyer_tout(client->socket, charge, longueur)) {
        free(charge);
        client->ferme = true;
        return false;
    }
    free(charge);
    return true;
}

bool ws_envoyer(WsClient *client, const char *texte)
{
    return envoyer_trame(client, texte, 0x1);
}

char *ws_recevoir(WsClient *client)
{
    unsigned char tampon[65536];
    ssize_t lus;
    size_t decalage = 0;

    if (client == NULL || client->ferme) {
        return NULL;
    }
    lus = recv(client->socket, tampon, sizeof tampon, 0);
    if (lus == 0) {
        client->ferme = true;
        return NULL;
    }
    if (lus < 0) {
        if (errno == EAGAIN || errno == EWOULDBLOCK) {
            return NULL;
        }
        client->ferme = true;
        return NULL;
    }
    for (;;) {
        unsigned char opcode;
        unsigned long long longueur;
        size_t entete;

        if (lus - (ssize_t)decalage < 2) {
            return NULL;
        }
        opcode = tampon[decalage] & 0x0F;
        longueur = tampon[decalage + 1] & 0x7F;
        entete = 2;
        if (longueur == 126) {
            if (lus - (ssize_t)decalage < 4) return NULL;
            longueur = ((unsigned long long)tampon[decalage + 2] << 8) |
                       tampon[decalage + 3];
            entete = 4;
        } else if (longueur == 127) {
            if (lus - (ssize_t)decalage < 10) return NULL;
            longueur = 0;
            for (int i = 0; i < 8; i++) {
                longueur = (longueur << 8) | tampon[decalage + 2 + i];
            }
            entete = 10;
        }
        if (tampon[decalage + 1] & 0x80) {
            entete += 4; /* masque serveur : rare, ignoré */
        }
        if ((size_t)lus - decalage < entete + longueur) {
            return NULL;
        }
        if (opcode == 0x8) {
            client->ferme = true;
            return NULL;
        }
        if (opcode == 0x9) {
            envoyer_trame(client, "", 0xA);
            decalage += entete + (size_t)longueur;
            continue;
        }
        if (opcode == 0xA) {
            decalage += entete + (size_t)longueur;
            continue;
        }
        if (opcode == 0x1 || opcode == 0x2) {
            char *texte = page_dupliquer_n((char *)tampon + decalage + entete,
                                           (size_t)longueur);
            return texte;
        }
        decalage += entete + (size_t)longueur;
    }
}

void ws_fermer(WsClient *client)
{
    if (client == NULL) {
        return;
    }
    if (!client->ferme && client->socket >= 0) {
        envoyer_trame(client, "", 0x8);
        close(client->socket);
    }
    free(client->hote);
    free(client->chemin);
    free(client);
}
