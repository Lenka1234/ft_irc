#pragma once

#include <string>
#include <vector>
#include <map>
#include <iostream>
#include <cerrno>
#include <cstring>
#include <cstdlib>

#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <fcntl.h>
#include <poll.h>
#include <sstream>

#include "ServerState.hpp"
#include "Framing.hpp"

class Server
{
	private:
		int _port;
		std::string _password;

		int _server_fd;
		struct sockaddr_in _serverAddr;

		std::vector<pollfd> _pollFds;

		ServerState _state;

	private:
		void acceptClient();
		void handleClient(int fd);
		void removeClient(int fd);

		// pop 1 line without "\r\n", return true with success
		bool popLine(std::string &buffer, std::string &line);

		void processLine(Client &cl, const std::string &line);
		void tryRegister(Client &cl);
		//void sendToClient(int fd, const std::string &msg);
		void enqueueToClient(int fd, const std::string &msg);
		void flushClient(int fd);

		void handleJoin(Client &cl, const std::string &line);
		void sendNamesReply(Client &cl, Channel &ch);
		void broadcastToChannel(Channel &ch, const std::string &msg);

	public:
		Server(int port, const std::string &password);
		~Server();

		void initSocket();
		void start();
};
