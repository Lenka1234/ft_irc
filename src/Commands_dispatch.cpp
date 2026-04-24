/* ************************************************************************** */
/*                                                                            */
/*                                                        :::      ::::::::   */
/*   Commands_dispatch.cpp                              :+:      :+:    :+:   */
/*                                                    +:+ +:+         +:+     */
/*   By: lhusarov <lhusarov@student.42.fr>          +#+  +:+       +#+        */
/*                                                +#+#+#+#+#+   +#+           */
/*   Created: 2026/04/19 13:39:13 by afajnoro          #+#    #+#             */
/*   Updated: 2026/04/24 18:50:39 by lhusarov         ###   ########.fr       */
/*                                                                            */
/* ************************************************************************** */

#include "Server.hpp"
#include "IrcParser.hpp"
#include "Logger.hpp"

#include <iostream>
#include <sstream>
#include <set>

/*
** standard IRC numeric reply line.
**
** Output shape:
**   :ircserv <code> <nick-or-*> <tail>\r\n
**
** Example:
**   :ircserv 461 azyabeth PASS :Not enough parameters\r\n
*/

static std::string makePrefix(const Client &cl)
{
    return ":" + cl.nick + "!" + cl.user + "@localhost";
}

static bool isMember(Channel &ch, int fd)
{
    return ch.members.find(fd) != ch.members.end();
}

static std::string makeNumeric(const Client &cl, int code, const std::string &tail)
{
    std::ostringstream oss;

    oss << ":ircserv ";

    if (code < 10)
        oss << "00";
    else if (code < 100)
        oss << "0";

    oss << code << " ";

    if (!cl.nick.empty())
        oss << cl.nick << " ";
    else
        oss << "* ";

    oss << tail;
    oss << "\r\n";

    return oss.str();
}

void Server::processLine(Client &cl, const std::string &line)
{
    IrcCommand cmd = IrcParser::parse(line);
    if (cmd.cmd.empty())
        return;

    LOG("CMD=" << cmd.cmd);
    for (size_t i = 0; i < cmd.params.size(); ++i)
        LOG(" [" << cmd.params[i] << "]");
    LOG("\n");

    if (cmd.cmd == "CAP")
    {
        handleCap(cl, cmd);
        return;
    }
    if (cmd.cmd == "PING")
    {
        pingCommand(cl, cmd);
        return;
    }
    if (cmd.cmd == "QUIT")
    {
        quitCommand(cl, cmd);
        return;
    }
    if (cmd.cmd == "PASS")
    {
        passCommand(cl, cmd);
        return;
    }
    if (cmd.cmd == "NICK")
    {
        nickCommand(cl, cmd);
        return;
    }
    if (cmd.cmd == "USER")
    {
        userCommand(cl, cmd);
        return;
    }

    if (!cl.registered)
    {
        if (cmd.cmd != "PASS" && cmd.cmd != "NICK" && cmd.cmd != "USER")
        {
            enqueueToClient(cl.fd, makeNumeric(cl, 451, ":You have not registered"));
            return;
        }
    }

    if (cmd.cmd == "JOIN")
    {
        joinCommand(cl, cmd);
        return;
    }

    if (cmd.cmd == "TOPIC")
    {
        handleTopic(cl, cmd);
        return;
    }

    if (cmd.cmd == "MODE")
    {
        handleMode(cl, cmd);
        return;
    }

    if (cmd.cmd == "INVITE")
    {
        inviteCommand(cl, cmd);
        return;
    }

    if (cmd.cmd == "KICK")
    {
        kickCommand(cl, cmd);
        return;
    }

    if (cmd.cmd == "PRIVMSG")
    {
        privmsgCommand(cl, cmd);
        return;
    }

    if (cmd.cmd == "NOTICE")
    {
        noticeCommand(cl, cmd);
        return;
    }

    if (cmd.cmd == "NAMES")
    {
        namesCommand(cl, cmd);
        return;
    }

    if (cmd.cmd == "PART")
    {
        partCommand(cl, cmd);
        return;
    }
}

void Server::tryRegister(Client &cl)
{
	LOG("[tryRegister] fd=" << cl.fd << " registered=" << cl.registered << " pass_ok=" << cl.pass_ok
		<< " nick='" << cl.nick << "'" << " user='" << cl.user << "'"  << "\n");
    if (cl.registered)
    {
        LOG("[tryRegister] already registered -> return\n");
        return;
    }

    if (cl.capActive)
        return;

    if (!cl.pass_ok)
    {
        LOG("[tryRegister] pass_ok is false -> return\n");
        return;
    }

    if (cl.nick.empty())
    {
        LOG("[tryRegister] nick empty -> return\n");
        return;
    }

    if (cl.user.empty())
    {
        LOG("[tryRegister] user empty -> return\n");
        return;
    }

    cl.registered = true;
    LOG("[tryRegister] SUCCESS -> registered=true, sending 001\n");
	std::cout << "New client registered, fd: " << cl.fd << " nick: " << cl.nick << std::endl;

    enqueueToClient(cl.fd, ":ircserv 001 " + cl.nick + " :Welcome to the Internet Relay Network " + cl.nick + "\r\n");
}

void Server::pingCommand(Client &cl, const IrcCommand &cmd)
{
    std::string token = "";
    if (!cmd.params.empty())
        token = cmd.params[0];

    if (!token.empty())
        enqueueToClient(cl.fd, "PONG :" + token + "\r\n");
    else
        enqueueToClient(cl.fd, "PONG\r\n");
}

void Server::passCommand(Client &cl, const IrcCommand &cmd)
{
    if (cl.registered)
    {
        enqueueToClient(cl.fd, makeNumeric(cl, 462, ":You may not reregister"));
        return;
    }

    if (cmd.params.size() < 1)
    {
        enqueueToClient(cl.fd, makeNumeric(cl, 461, "PASS :Not enough parameters"));
        return;
    }

    if (cmd.params[0] != _password)
    {
        cl.pass_ok = false;
        enqueueToClient(cl.fd, makeNumeric(cl, 464, ":Password incorrect"));
        return;
    }

    cl.pass_ok = true;
    tryRegister(cl);
}

void Server::nickCommand(Client &cl, const IrcCommand &cmd)
{
    if (cmd.params.size() < 1)
    {
        enqueueToClient(cl.fd, makeNumeric(cl, 431, ":No nickname given"));
        return;
    }

    std::string newNick = cmd.params[0];

    if (newNick.empty())
    {
        enqueueToClient(cl.fd, makeNumeric(cl, 431, ":No nickname given"));
        return;
    }

    Client *other = _state.findClientByNick(newNick);
    if (other && other->fd != cl.fd)
    {
        enqueueToClient(cl.fd, makeNumeric(cl, 433, newNick + " :Nickname is already in use"));
        return;
    }

    cl.nick = newNick;
    tryRegister(cl);
}

void Server::userCommand(Client &cl, const IrcCommand &cmd)
{
    if (cl.registered)
    {
        enqueueToClient(cl.fd, makeNumeric(cl, 462, ":You may not reregister"));
        return;
    }
    if (cmd.params.size() < 4)
    {
        enqueueToClient(cl.fd, makeNumeric(cl, 461, "USER :Not enough parameters"));
        return;
    }
    cl.user = cmd.params[0];
    cl.realname = cmd.params[3];
    tryRegister(cl);
}

void Server::quitCommand(Client &cl, const IrcCommand &cmd)
{
    int fd = cl.fd;

    std::string reason = "Client Quit";
	std::cout << "Nick: " << cl.nick << ", fd: " << cl.fd << " has left\n";
    if (!cmd.params.empty() && !cmd.params[0].empty())
        reason = cmd.params[0];
    if (cl.nick.empty())
    {
        removeClient(fd);
        return;
    }
    std::string msg = makePrefix(cl) + " QUIT :" + reason + "\r\n";
    std::set<int> targets;
    for (std::map<std::string, Channel>::iterator chit = _state.channels.begin();
         chit != _state.channels.end(); ++chit)
    {
        Channel &ch = chit->second;
        if (!isMember(ch, fd))
            continue;

        for (std::map<int, ChannelMember>::iterator mit = ch.members.begin();
             mit != ch.members.end(); ++mit)
        {
            int otherFd = mit->first;
            if (otherFd != fd)
                targets.insert(otherFd);
        }
    }
    for (std::set<int>::iterator it = targets.begin(); it != targets.end(); ++it)
        enqueueToClient(*it, msg);
    removeClient(fd);
}
