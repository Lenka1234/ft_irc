#include "../include/Server.hpp"

int main(int argc, char **argv)
{
	if (argc != 3)
	{
		std::cout << "Usage: ./ircserv <port> <password>\n";
		return 1;
	}

	int port = std::atoi(argv[1]);
	std::string password = argv[2];

	Server server(port, password);

	server.initSocket();
	server.start();
}
