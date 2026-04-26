/* ************************************************************************** */
/*                                                                            */
/*                                                        :::      ::::::::   */
/*   main.cpp                                           :+:      :+:    :+:   */
/*                                                    +:+ +:+         +:+     */
/*   By: afajnoro <afajnoro@student.42prague.com    +#+  +:+       +#+        */
/*                                                +#+#+#+#+#+   +#+           */
/*   Created: 2026/04/14 13:48:25 by afajnoro          #+#    #+#             */
/*   Updated: 2026/04/26 18:32:23 by afajnoro         ###   ########.fr       */
/*                                                                            */
/* ************************************************************************** */

// bot/main.cpp
#include <cstdlib>
#include <iostream>
#include <cstring>      // std::memset
#include <signal.h>     // sigaction, SIGINT, SIGTERM
#include "Bot.hpp"

static Bot *g_bot = 0;

static void on_signal(int /*sig*/)
{
    if (g_bot)
        g_bot->requestStop();
}

static void install_signal(int sig)
{
    struct sigaction sa;
    std::memset(&sa, 0, sizeof(sa));
    sa.sa_handler = on_signal;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = 0; // no SA_RESTART

    if (sigaction(sig, &sa, 0) != 0)
        std::cerr << "sigaction failed for signal " << sig << "\n";
}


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
    g_bot = &bot;

    install_signal(SIGINT);
    install_signal(SIGTERM);
    
    if (!bot.connectAndRegister())
        return 1;

    bot.run(); // main loop: read, frame, parse, PING->PONG
    g_bot = 0;
    return 0;
}