/* ************************************************************************** */
/*                                                                            */
/*                                                        :::      ::::::::   */
/*   Server.hpp                                         :+:      :+:    :+:   */
/*                                                    +:+ +:+         +:+     */
/*   By: lhusarov <lhusarov@student.42.fr>          +#+  +:+       +#+        */
/*                                                +#+#+#+#+#+   +#+           */
/*   Created: 2026/04/20 11:09:22 by lhusarov          #+#    #+#             */
/*   Updated: 2026/04/20 11:09:24 by lhusarov         ###   ########.fr       */
/*                                                                            */
/* ************************************************************************** */

#pragma once

#include <string>
#include <vector>
#include <map>
#include <iostream>
#include <cerrno>
#include <cstring>
#include <cstdlib>
#include <iomanip>

#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <fcntl.h>
#include <poll.h>
#include <sstream>
#include <signal.h>

#include "Signal.hpp"
#include "ServerState.hpp"
#include "Framing.hpp"
#include "IrcParser.hpp"

class Server
{
	private:
		int _port;
		std::string _password;

		int _server_fd;
		struct sockaddr_in _serverAddr;

		std::vector<pollfd> _pollFds;

		ServerState _state;

		struct ModeContext
    {
        std::size_t argi;
        char sign;
        char outSign;
        std::string outModes;
        std::vector<std::string> outArgs;

        ModeContext() : argi(2), sign(0), outSign(0) {}
    };

    enum ModeStepResult
    {
        MODE_ERROR,
        MODE_CONTINUE,
        MODE_APPLY
    };

    ModeStepResult handleModeSign(
        Client &cl,
        char c,
        ModeContext &ctx
    );


		void processLine(Client &cl, const std::string &line);
		void acceptClient();
		void handleClient(int fd);
		void removeClient(int fd);

		void tryRegister(Client &cl);
		void enqueueToClient(int fd, const std::string &msg);
		void flushClient(int fd);

		void handleJoin(Client &cl, const std::string &line);
		void sendNamesReply(Client &cl, Channel &ch);
		void broadcastToChannel(Channel &ch, const std::string &msg);

		void pingCommand(Client &cl, const IrcCommand &cmd);
		void passCommand(Client &cl, const IrcCommand &cmd);
		void nickCommand(Client &cl, const IrcCommand &cmd);
		void userCommand(Client &cl, const IrcCommand &cmd);
		void joinCommand(Client &cl, const IrcCommand &cmd);
		void handleTopic(Client &cl, const IrcCommand &cmd);
		void handleMode(Client &cl, const IrcCommand &cmd);
		void namesCommand(Client &cl, const IrcCommand &cmd);
		void privmsgCommand(Client &cl, const IrcCommand &cmd);
		void partCommand(Client &cl, const IrcCommand &cmd);
		void handleCap(Client &cl, const IrcCommand &cmd);

		void inviteCommand(Client &cl, const IrcCommand &cmd);
		void kickCommand(Client &cl, const IrcCommand &cmd);

		void quitCommand(Client &cl, const IrcCommand &cmd);
		void noticeCommand(Client &cl, const IrcCommand &cmd);

		Channel *findChannelOrReply(Client &cl, const std::string &chan);
		bool requireMember(Client &cl, Channel &ch);
		bool requireOperator(Client &cl, Channel &ch);

		bool applyModeChar(Client &cl, Channel &ch, const IrcCommand &cmd,
    		const std::string &chan, char c, ModeContext &ctx);
		bool applyInviteOnlyMode(Channel &ch, ModeContext &ctx);
		bool applyTopicMode(Channel &ch, ModeContext &ctx);
		bool applyKeyMode(Client &cl, Channel &ch,
				const IrcCommand &cmd, ModeContext &ctx);
		bool applyLimitMode(Client &cl, Channel &ch,
        	const IrcCommand &cmd, ModeContext &ctx);
		bool applyOperatorMode(Client &cl, Channel &ch,
    		const IrcCommand &cmd, const std::string &chan, ModeContext &ctx);



	public:
		Server(int port, const std::string &password);
		~Server();

		void initSocket();
		void start();
};
