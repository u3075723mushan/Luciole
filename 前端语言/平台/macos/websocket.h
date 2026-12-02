/* websocket.h —— client WebSocket natif (RFC 6455, ws://) */

#ifndef LUCIOLE_WEBSOCKET_H
#define LUCIOLE_WEBSOCKET_H

#include <stdbool.h>

typedef struct WsClient WsClient;

WsClient *ws_connecter(const char *url, char **erreur);
bool ws_envoyer(WsClient *client, const char *texte);
char *ws_recevoir(WsClient *client);
void ws_fermer(WsClient *client);

#endif /* LUCIOLE_WEBSOCKET_H */
