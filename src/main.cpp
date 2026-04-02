#include "../include/Server.hpp"
#include "../include/Signal.hpp"

bool g_running = true;

void handleSignal(int sig)
{
    (void)sig;
    g_running = false;
}

int main(int argc, char **argv)
{
	if (argc != 3)
	{
		std::cout << "Usage: ./ircserv <port> <password>\n";
		return 1;
	}

	signal(SIGINT, handleSignal);
	signal(SIGTERM, handleSignal);

	int port = std::atoi(argv[1]);
	std::string password = argv[2];

	Server server(port, password);

	server.initSocket();
	server.start();
}
