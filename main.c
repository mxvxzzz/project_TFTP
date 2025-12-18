#include <stdio.h>
#include <winsock2.h>
#include "tftp_server.h"

int main() {
    SOCKET serveurSocket;

    if (tftp_server_init(&serveurSocket) != TFTPSERV_OK) {
        printf("Initialisation echouee. Fermeture.\n");
        return 1;
    }

    printf("Serveur actif. Pret a traiter les demandes.\n");

    while (1) {
        enum tftp_err status = tftp_server_run(serveurSocket);

        if (status != TFTPSERV_OK) {
            printf("Erreur. Attente nouvelle requete.\n");
        } else {
            printf("Operation terminee avec succes.\n");
        }
    }



    return 0;
}
