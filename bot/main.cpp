/* ************************************************************************** */
/*                                                                            */
/*                                                        :::      ::::::::   */
/*   main.cpp                                           :+:      :+:    :+:   */
/*                                                    +:+ +:+         +:+     */
/*   By: afajnoro <afajnoro@student.42prague.com    +#+  +:+       +#+        */
/*                                                +#+#+#+#+#+   +#+           */
/*   Created: 2026/04/14 13:48:25 by afajnoro          #+#    #+#             */
/*   Updated: 2026/04/14 13:54:34 by afajnoro         ###   ########.fr       */
/*                                                                            */
/* ************************************************************************** */

// bot/main.cpp
#include <cstdlib>
#include <iostream>
#include "Bot.hpp"

int main(int argc, char **argv)
{
    if (argc < 4 || argc > 5)
    {
        std::cerr << "Usage: " << argv[0] << " <host> <port> <password> [nick]\n";
        return 1;
    }

    std::string host = argv[1];
    int port = std::atoi(argv[2]);
    std::string pass = argv[3];
    std::string nick = (argc == 5 ? argv[4] : "Trillian-Astra");

    if (port <= 0 || port > 65535)
    {
        std::cerr << "Invalid port.\n";
        return 1;
    }

    Bot bot(host, port, pass, nick);
    if (!bot.connectAndRegister())
        return 1;

    bot.run(); // main loop: read, frame, parse, PING->PONG
    return 0;
}