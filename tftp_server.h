/*
 * tftp_server.h
 *
 *  Created on: 4th march 2024
 *      Author: Vincent Van Assche
 */

#ifndef TFTP_SERVER_H_
#define TFTP_SERVER_H_

#include "winsock2.h"

#define MAX_CHUNCK_SIZE 512	// Maximal number of octets from the file sent in one packet

/**
 * Error codes to be used by TFTP functions
 */
enum tftp_err {
	TFTPSERV_UNDEFINED_ERROR = 0,
	TFTPSERV_NO_SUCH_FILE = 1,
	TFTPSERV_ACCESS_VIOLATION = 2,
	TFTPSERV_DISK_FULL = 3,
	TFTPSERV_ILLEGAL_OPERATION = 4,
	TFTPSERV_UNKNOWN_ID = 5,
	TFTPSERV_FILE_ALLREADY_EXISTS = 6,
	TFTPSERV_NO_SUCH_USER = 7,
	TFTPSERV_OK,
	TFTPSERV_ERR,
};

/***
 * Create and bind the socket
 */
enum tftp_err tftp_server_init(SOCKET * socket);

/***
 * Wait for a request and handle the file transfer
 */
enum tftp_err tftp_server_run(SOCKET socket);

#endif /* TFTP_SERVER_H_ */
