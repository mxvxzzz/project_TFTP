#include "tftp_server.h"
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <io.h>
#include <stdlib.h>


enum tftp_err tftp_server_init(SOCKET * serverSocket) {
    WSADATA wsInfo;
    struct sockaddr_in localAddr;
    int status;
    unsigned short port = 69;

    status = WSAStartup(MAKEWORD(2, 2), &wsInfo);
    if (status != 0) {
        printf("[ERREUR] Initialisation WSA echouee : %d\n", status);
        return TFTPSERV_ERR;
    }

    *serverSocket = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (*serverSocket == INVALID_SOCKET) {
        printf("[ERREUR] Impossible de creer le socket : %d\n", WSAGetLastError());
        return TFTPSERV_ERR;
    }

    memset(&localAddr, 0, sizeof(localAddr));
    localAddr.sin_family = AF_INET;
    localAddr.sin_addr.s_addr = htonl(INADDR_ANY);
    localAddr.sin_port = htons(port);

    status = bind(*serverSocket, (struct sockaddr*) &localAddr, sizeof(localAddr));
    if (status == SOCKET_ERROR) {
        printf("[ERREUR] Echec du bind sur le port %d : %d\n", port, WSAGetLastError());
        closesocket(*serverSocket);
        WSACleanup();
        return TFTPSERV_ERR;
    }

    printf("[INFO] Serveur TFTP actif sur le port %d\n", port);
    return TFTPSERV_OK;
}

enum tftp_err tftp_server_run(SOCKET serverSocket) {
    struct sockaddr_in client;
    int clientLen = sizeof(client);
    uint8_t recvBuffer[516];
    int recvBytes;

    printf("\n[INFO] En attente d'une nouvelle demande...\n");
    recvBytes = recvfrom(serverSocket, (char*)recvBuffer, sizeof(recvBuffer), 0,
                         (struct sockaddr*) &client, &clientLen);
    if (recvBytes < 0) {
        printf("[ERREUR] Reception echouee : %d\n", WSAGetLastError());
        return TFTPSERV_ERR;
    }

    uint16_t codeOp = (recvBuffer[0] << 8) | recvBuffer[1];
    if (codeOp != 1 && codeOp != 2) {
        printf("[ERREUR] Opcode non reconnu : %d\n", codeOp);
        return TFTPSERV_ERR;
    }

    char fichier[13];
    int idx = 2, pos = 0;
    while (idx < recvBytes && recvBuffer[idx] != 0 && pos < 12) {
        fichier[pos++] = recvBuffer[idx++];
    }
    fichier[pos] = '\0';
    idx++;

    printf("[INFO] Nom du fichier demande : %s\n", fichier);

    char transfertMode[10];
    pos = 0;
    while (idx < recvBytes && recvBuffer[idx] != 0 && pos < 9) {
        transfertMode[pos++] = recvBuffer[idx++];
    }
    transfertMode[pos] = '\0';

    if (strcmp(transfertMode, "octet") != 0) {
        printf("[ERREUR] Mode de transfert non accepte : %s\n", transfertMode);
        return TFTPSERV_ERR;
    }

    printf("[INFO] Mode : %s\n", transfertMode);

    if (codeOp == 1 && _access(fichier, 0) != 0) {
        printf("[ERREUR] Le fichier n'existe pas.\n");
        return TFTPSERV_NO_SUCH_FILE;
    } else if (codeOp == 2 && _access(fichier, 0) == 0) {
        printf("[ERREUR] Un fichier portant ce nom existe deja.\n");
        return TFTPSERV_FILE_ALLREADY_EXISTS;
    }

    SOCKET dataSocket = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (dataSocket == INVALID_SOCKET) {
        printf("[ERREUR] Echec creation socket pour transfert.\n");
        return TFTPSERV_ERR;
    }

    if (connect(dataSocket, (struct sockaddr*)&client, clientLen) == SOCKET_ERROR) {
        printf("[ERREUR] Connexion impossible avec le client.\n");
        closesocket(dataSocket);
        return TFTPSERV_ERR;
    }

    printf("[INFO] Client connecte avec succes.\n");

    if (codeOp == 1) {
        FILE* fichierLecture = fopen(fichier, "rb");
        if (fichierLecture == NULL) {
            printf("[ERREUR] Impossible d'ouvrir le fichier.\n");
            closesocket(dataSocket);
            return TFTPSERV_ERR;
        }

        uint16_t bloc = 1;
        uint8_t blocData[MAX_CHUNCK_SIZE];
        uint8_t packet[4 + MAX_CHUNCK_SIZE];

        while (1) {
            int lu = fread(blocData, 1, MAX_CHUNCK_SIZE, fichierLecture);

            packet[0] = 0x00;
            packet[1] = 0x03;
            packet[2] = (bloc >> 8) & 0xFF;
            packet[3] = bloc & 0xFF;
            memcpy(&packet[4], blocData, lu);

            if (send(dataSocket, (char*)packet, 4 + lu, 0) == SOCKET_ERROR) {
                printf("[ERREUR] Echec envoi bloc %d\n", bloc);
                fclose(fichierLecture);
                closesocket(dataSocket);
                return TFTPSERV_ERR;
            }

            printf("[DATA] Bloc %d transmis (%d octets).\n", bloc, lu);

            uint8_t ack[4];
            int lenAck = recv(dataSocket, (char*)ack, sizeof(ack), 0);
            if (lenAck != 4 || ack[1] != 0x04 || ack[2] != packet[2] || ack[3] != packet[3]) {
                printf("[ERREUR] ACK incorrect pour bloc %d\n", bloc);
                fclose(fichierLecture);
                closesocket(dataSocket);
                return TFTPSERV_ERR;
            }

            printf("[ACK] Bloc %d confirme.\n", bloc);

            if (lu < MAX_CHUNCK_SIZE) {
                printf("[INFO] Fin de fichier atteinte.\n");
                break;
            }
            bloc++;
        }

        fclose(fichierLecture);
        closesocket(dataSocket);
        return TFTPSERV_OK;
    }

    if (codeOp == 2) {
        FILE* fichierEcriture = fopen(fichier, "wb");
        if (fichierEcriture == NULL) {
            printf("[ERREUR] Ecriture fichier impossible.\n");
            closesocket(dataSocket);
            return TFTPSERV_ERR;
        }

        uint8_t ack0[4] = {0x00, 0x04, 0x00, 0x00};
        send(dataSocket, (char*)ack0, 4, 0);
        printf("[ACK] Initial envoye (bloc 0).\n");

        printf("[INFO] En attente des donnees du client...\n");
        uint16_t blocAttendu = 1;

        while (1) {
            uint8_t packet[516];
            int recu = recv(dataSocket, (char*)packet, sizeof(packet), 0);
            if (recu < 4 || packet[1] != 0x03) {
                printf("[ERREUR] Paquet data invalide.\n");
                fclose(fichierEcriture);
                closesocket(dataSocket);
                return TFTPSERV_ERR;
            }

            uint16_t blocRecu = (packet[2] << 8) | packet[3];

            if (blocRecu == blocAttendu) {
                int taille = recu - 4;
                fwrite(&packet[4], 1, taille, fichierEcriture);
                printf("[DATA] Bloc %d enregistre (%d octets).\n", blocRecu, taille);

                uint8_t ack[4] = {0x00, 0x04, packet[2], packet[3]};
                send(dataSocket, (char*)ack, 4, 0);
                printf("[ACK] Bloc %d confirme.\n", blocRecu);

                if (taille < MAX_CHUNCK_SIZE) {
                    printf("[INFO] Transfert termine.\n");
                    break;
                }
                blocAttendu++;
            } else {
                uint8_t ack[4] = {0x00, 0x04, packet[2], packet[3]};
                send(dataSocket, (char*)ack, 4, 0);
                printf("[WARN] Bloc %d duplique, ACK renvoye.\n", blocRecu);
            }
        }

        fclose(fichierEcriture);
        closesocket(dataSocket);
        return TFTPSERV_OK;
    }

    closesocket(dataSocket);
    return TFTPSERV_OK;
}
