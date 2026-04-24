/* ************************************************************************** */
/*                                                                            */
/*                                                        :::      ::::::::   */
/*   main.cpp                                           :+:      :+:    :+:   */
/*                                                    +:+ +:+         +:+     */
/*   By: lhusarov <lhusarov@student.42.fr>          +#+  +:+       +#+        */
/*                                                +#+#+#+#+#+   +#+           */
/*   Created: 2026/04/20 11:10:15 by lhusarov          #+#    #+#             */
/*   Updated: 2026/04/20 12:06:09 by lhusarov         ###   ########.fr       */
/*                                                                            */
/* ************************************************************************** */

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
		std::cerr << "Usage: ./ircserv <port> <password>\n";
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
